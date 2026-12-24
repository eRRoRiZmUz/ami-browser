#include "chrome/browser/ui/views/tabs/vertical/ami_google.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/utf_string_conversions.h"
#include "base/supports_user_data.h"
#include "base/timer/timer.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profiles_state.h"
#include "chrome/browser/ui/views/tabs/vertical/ami_sidebar.h"
#include "content/public/browser/storage_partition.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "net/cookies/cookie_options.h"
#include "net/cookies/cookie_partition_key_collection.h"
#include "net/cookies/site_for_cookies.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/data_decoder/public/cpp/decode_image.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/gfx/codec/png_codec.h"
#include "url/gurl.h"

namespace {

constexpr char kAccounts[] = "https://accounts.google.com/";
constexpr char kList[] =
    "https://accounts.google.com/ListAccounts?gpsia=1&source=AmiBrowser&"
    "json=standard";
constexpr size_t kMostBytes = 512 * 1024;
constexpr int kPhotoSize = 96;

constexpr net::NetworkTrafficAnnotationTag kTraffic =
    net::DefineNetworkTrafficAnnotation("ami_google_account", R"(
      semantics {
        sender: "Ami space"
        description: "Asks Google for the name and the picture of the account "
          "that is signed in, to show them on the space."
        trigger: "The person signs in to Google in a space, or opens it again."
        data: "The Google cookies of the space."
        destination: GOOGLE_OWNED_SERVICE
      }
      policy {
        cookies_allowed: YES
        cookies_store: "user"
        setting: "Signing out of Google stops it."
        policy_exception_justification: "Not a managed browser."
      })");

class AmiGoogle : public base::SupportsUserData::Data,
                  public network::mojom::CookieChangeListener {
 public:
  explicit AmiGoogle(Profile* profile) : profile_(profile) {
    Cookies()->AddCookieChangeListener(GURL(kAccounts), "SID",
                                       receiver_.BindNewPipeAndPassRemote());
    Look();
  }

  // network::mojom::CookieChangeListener:
  void OnCookieChange(const net::CookieChangeInfo&) override {
    // Signing in writes the cookies several times.
    timer_.Start(FROM_HERE, base::Seconds(2), this, &AmiGoogle::Look);
  }

 private:
  network::mojom::CookieManager* Cookies() {
    return profile_->GetDefaultStoragePartition()
        ->GetCookieManagerForBrowserProcess();
  }

  void Look() {
    Cookies()->GetCookieList(
        GURL(kAccounts), net::CookieOptions::MakeAllInclusive(),
        net::CookiePartitionKeyCollection(),
        base::BindOnce(&AmiGoogle::OnCookies, weak_factory_.GetWeakPtr()));
  }

  void OnCookies(const net::CookieAccessResultList& cookies,
                 const net::CookieAccessResultList&) {
    // Nothing is asked from Google before the person signs in there.
    if (std::ranges::none_of(cookies, [](const auto& item) {
          return item.cookie.Name() == "SID";
        })) {
      Forget();
      return;
    }
    Get(GURL(kList), /*with_cookies=*/true, &AmiGoogle::OnAccounts);
  }

  void Get(const GURL& url,
           bool with_cookies,
           void (AmiGoogle::*done)(std::optional<std::string>)) {
    auto request = std::make_unique<network::ResourceRequest>();
    request->url = url;
    request->credentials_mode = network::mojom::CredentialsMode::kOmit;
    if (with_cookies) {
      request->method = "POST";
      request->headers.SetHeader("Origin", "https://www.google.com");
      request->credentials_mode = network::mojom::CredentialsMode::kInclude;
      request->site_for_cookies = net::SiteForCookies::FromUrl(url);
    }
    loader_ = network::SimpleURLLoader::Create(std::move(request), kTraffic);
    if (with_cookies) {
      loader_->AttachStringForUpload(" ", "application/x-www-form-urlencoded");
    }
    loader_->DownloadToString(
        profile_->GetDefaultStoragePartition()
            ->GetURLLoaderFactoryForBrowserProcess()
            .get(),
        base::BindOnce(done, weak_factory_.GetWeakPtr()), kMostBytes);
  }

  // ["gaia.l.a.r", [["gaia.l.a", 1, name, address, picture, ...], ...]]
  void OnAccounts(std::optional<std::string> body) {
    std::optional<base::ListValue> answer =
        body ? base::JSONReader::ReadList(*body, base::JSON_PARSE_RFC)
             : std::nullopt;
    if (!answer || answer->size() < 2 || !(*answer)[1].is_list()) {
      return;
    }
    const base::ListValue& accounts = (*answer)[1].GetList();
    // The account can be signed out while its cookie is still here.
    if (accounts.empty()) {
      Forget();
      return;
    }
    if (!accounts[0].is_list()) {
      return;
    }
    const base::ListValue& account = accounts[0].GetList();
    auto text = [&](size_t i) {
      return i < account.size() && account[i].is_string()
                 ? account[i].GetString()
                 : std::string();
    };
    const std::string name = text(2);
    const std::string email = text(3);
    if (email.empty()) {
      return;
    }
    const base::DictValue* look = AmiSpaceLook(profile_->GetPath());
    const std::string* old = look ? look->FindString("email") : nullptr;
    if (!old || *old != email) {
      Forget();
      SetAmiSpaceLook(profile_->GetPath(), "email", base::Value(email));
      // A name the person chose stays.
      if (!name.empty() && IsAmiSpaceNameGiven(profile_->GetPath())) {
        profiles::UpdateProfileName(profile_, base::UTF8ToUTF16(name));
      }
    }
    std::string photo = text(4);
    if (const size_t size = photo.rfind("=s"); size != std::string::npos) {
      photo = photo.substr(0, size) + "=s96-c";
    }
    const GURL url(photo);
    if (url.SchemeIs("https") && url.DomainIs("googleusercontent.com")) {
      Get(url, /*with_cookies=*/false, &AmiGoogle::OnPhoto);
    }
  }

  void OnPhoto(std::optional<std::string> body) {
    if (!body) {
      return;
    }
    data_decoder::DecodeImageIsolated(
        base::as_byte_span(*body), data_decoder::mojom::ImageCodec::kDefault,
        /*shrink_to_fit=*/true, data_decoder::kDefaultMaxSizeInBytes,
        gfx::Size(kPhotoSize, kPhotoSize),
        base::BindOnce(&AmiGoogle::OnDecoded, weak_factory_.GetWeakPtr()));
  }

  void OnDecoded(const SkBitmap& bitmap) {
    std::optional<std::vector<uint8_t>> png;
    if (!bitmap.drawsNothing() && bitmap.width() <= 512 &&
        bitmap.height() <= 512) {
      png = gfx::PNGCodec::EncodeBGRASkBitmap(bitmap, false);
    }
    if (png) {
      SetAmiSpaceLook(profile_->GetPath(), "photo",
                      base::Value(base::Base64Encode(*png)));
    }
  }

  void Forget() {
    SetAmiSpaceLook(profile_->GetPath(), "email", base::Value());
    SetAmiSpaceLook(profile_->GetPath(), "photo", base::Value());
  }

  const raw_ptr<Profile> profile_;
  mojo::Receiver<network::mojom::CookieChangeListener> receiver_{this};
  std::unique_ptr<network::SimpleURLLoader> loader_;
  base::OneShotTimer timer_;
  base::WeakPtrFactory<AmiGoogle> weak_factory_{this};
};

}  // namespace

void WatchAmiGoogle(Profile* profile) {
  static const char kKey[] = "AmiGoogle";
  if (!profile->GetUserData(kKey)) {
    profile->SetUserData(kKey, std::make_unique<AmiGoogle>(profile));
  }
}
