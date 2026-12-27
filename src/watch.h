// What belongs to one video: similar videos, comments, and what the user thinks of it.
// This file knows what to ask and how to read the answers; side.h shows them.
#pragma once
#include <string>
#include <vector>
#include "account.h"

// A text field of a small protobuf message, and such a message in Base64 for web addresses.
void Field(std::string* m, int number, const std::string& s);
std::string Base64(const std::string& s);

// The answer to each comes from YouTube's TV app, the only one that accepts a TV sign-in.
enum Rating { RATE_NONE, RATE_LIKE, RATE_DISLIKE };

struct VideoAsk {                  // one request, before the account's key is added
    std::string path, what, mask;
    bool web = false;              // as the website and without an account, see WebRequest
    bool embed = false;            // with web: as the player that other websites put into their pages
    bool site = false;             // as the website, with its own sign-in, see website.h
};
VideoAsk WatchAsk(const std::string& video);
VideoAsk SimilarAsk(const std::string& more);
// For age-restricted videos YouTube names similar ones only to that player, without an account: the 12 for its end.
VideoAsk EndAsk(const std::string& video);
// The description of one is only in the answer about its streams, which says no to the video itself.
VideoAsk DescriptionAsk(const std::string& video);
std::string ReadDescriptionText(const std::string& json);
VideoAsk CommentsAsk(const std::string& mark);         // also for replies and for the next part of either
// What the account thinks of a video, as YouTube has it, and what to send with a change of it.
struct LikeState {
    bool known = false;            // false: the answer does not say
    Rating rating = RATE_NONE;
    std::string like, dislike, remove;     // YouTube's params for each change. Empty if it gave none
    std::string said;              // for the log
};
VideoAsk LikeStateAsk(const std::string& video);       // only that, to see whether a rating has arrived
LikeState ReadLikeState(const std::string& json);
VideoAsk RateAsk(const std::string& video, Rating rating, const LikeState& state);
// parent: the comment that is replied to, or empty. text: with \n between lines.
VideoAsk WriteAsk(const std::string& video, const std::string& parent, const std::string& text);

// What a Subscribe button of YouTube says: whether the account is subscribed, and what to send to change it.
#define SUBSCRIBE_BUTTON "subscribeButtonRenderer(subscribed,serviceEndpoints(authDeterminedCommand.authenticatedCommand." \
    "subscribeEndpoint.params,subscribeEndpoint.params,unsubscribeEndpoint.params))"
// Whether the account is subscribed also stands apart from the button, and only this one is always right.
#define SUBSCRIBED "frameworkUpdates.entityBatchUpdate.mutations.payload.subscriptionStateEntity"
struct SubscribeState {
    bool known = false, subscribed = false;        // known: YouTube said whether the account is subscribed
    std::string on, off;           // params for subscribing and unsubscribing
};
// p: the subscribeButtonRenderer. Both are in channel.cpp.
void ReadSubscribeButton(const char* p, SubscribeState* state);
// 1 if the answer says that the account is subscribed now, 0 if it is not, -1 if it does not say.
int ReadSubscribed(const std::string& json, const std::string& id);

struct Owner {
    std::string name, id, photo, subscribers;      // id is empty if not known
    SubscribeState sub;
};

struct WatchInfo {
    LikeState like;
    std::string more;              // YouTube's mark for further similar videos
    std::string top, newest;       // its marks for the comments. Empty if there are none
    std::string count;             // how many comments, as "2.4M"
    std::string title, views, date, likes, description;        // as YouTube words them, such as "19 million likes"
    std::vector<Owner> owners;     // the channel, or several if they made the video together
};
WatchInfo ReadWatch(const std::string& json);
std::string ReadSimilarMore(const std::string& json);

struct CommentText {
    std::string id, name, photo, age, likes, text, badge;
    std::string mark;              // for its replies
    std::string to;                // "@name" if it starts with one, as an answer to another reply does
    int replies;
    bool liked;                    // by the user
};
// Liking a comment takes two steps: YouTube makes up a key for it on the page with its replies, and
// that key is then sent back. mark: the one for the replies.
VideoAsk LikeKeyAsk(const std::string& mark);
std::string ReadLikeKey(const std::string& json, bool like);     // like: or take the like back
VideoAsk CommentLikeAsk(const std::string& key);
bool ReadCommentLiked(const std::string& json);

// next: the mark for what comes after these, or empty. False if the answer has no comments part.
bool ReadComments(const std::string& json, std::vector<CommentText>* all, std::string* next);

enum Written { WRITTEN, WRITE_REFUSED, WRITE_UNSURE, WRITE_ELSEWHERE };   // the last: only the website may write there
// id: the new comment, if YouTube names it. reason: for the user only, not for the log.
Written ReadWritten(const std::string& json, int status, std::string* id, std::string* reason);
// The names of the parts of an answer, for the log. No contents.
std::string AnswerParts(const std::string& json);
