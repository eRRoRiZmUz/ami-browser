// Who is signed in to Google in a space: the name, the address and the picture
// of the account go to the look of the space.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_AMI_GOOGLE_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_AMI_GOOGLE_H_

class Profile;

// Follows the Google session of `profile` for as long as it is open.
void WatchAmiGoogle(Profile* profile);

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_AMI_GOOGLE_H_
