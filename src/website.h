// The sign-in of YouTube's website: the cookies of a browser. YouTube takes some things only from there and not
// from a sign-in with a code. The user copies the cookies over once; cookies.h has the window for that.
// They are as good as the password, so they are kept encrypted, go only to www.youtube.com, and never into the log.
#pragma once
#include <string>
#include "account.h"

void WebsiteLoad();                    // reads what was kept from last time
bool WebsiteSignedIn();
// text: a cookies.txt file, or the line "Cookie: ..." of a browser. False with a reason if it has no sign-in in it.
bool WebsiteKeep(const std::string& text, std::string* why);
void WebsiteForget();                  // from this PC. Ends nothing at Google
const std::string& WebsiteCookieLine();        // "name=value; name=value", empty without a sign-in
std::string WebsiteHeaders();          // for www.youtube.com only: the cookies, and the proof that they are ours
// As the website, for the channel that is chosen in the app, or for the account as a whole. what: the members of the request.
Request WebsiteAsk(const std::string& path, const std::string& country, const std::string& what, bool channel = true);
// The website answers strangers too, so this is how to see that the cookies have run out.
bool WebsiteLoggedOut(const std::string& json);
// Asks who is signed in. The name is empty if YouTube does not say.
Request WebsiteCheckRequest(const std::string& country);
std::string ReadWebsiteName(const std::string& json);
