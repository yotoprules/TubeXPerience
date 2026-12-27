// The live chat of a video: what to ask YouTube, and how to read the answers. chat.h shows it.
#pragma once
#include "watch.h"

// Reading works as the website and without an account. The TV app would do too, but it leaves out paid
// messages and what YouTube itself says in the chat, such as that only subscribers can write.
VideoAsk ChatMarkAsk(const std::string& video);
// Returns YouTube's mark for the chat. Empty if there is none, with YouTube's words for why in *why.
// Replays, which belong to videos that are over, count as none.
std::string ReadChatMark(const std::string& json, std::string* why);
// The mark is for "Top chat", from which YouTube leaves out some messages. This makes it one for all.
std::string AllChatMark(const std::string& mark);
VideoAsk ChatAsk(const std::string& mark);

enum ChatWho { CHAT_VIEWER, CHAT_MEMBER, CHAT_MODERATOR, CHAT_OWNER };
struct ChatText {
    std::string id, author;        // author: the id of the channel
    std::string name, photo, text;
    std::string note;              // what stands above it: "$5.00", "New member", "Pinned by ..."
    ChatWho who;
    bool paid;                     // back and ink are YouTube's colors for the amount, as 0xRRGGBB
    unsigned back, ink;
};

// What happened in the chat, in the order in which it did.
enum ChatKind { CHAT_ADD, CHAT_REPLACE, CHAT_REMOVE, CHAT_REMOVE_AUTHOR };
struct ChatEvent { ChatKind kind; std::string id; ChatText text; };    // id: of the message or of the author
struct ChatPart {
    std::vector<ChatEvent> events;
    std::string next;              // the mark to ask with next. Empty if the chat is over
};
bool ReadChat(const std::string& json, ChatPart* part);        // false if it is no answer about a chat

// The website's sign-in gets a pass for writing with the chat itself, or YouTube's words for why not. Both can be empty.
VideoAsk ChatPassAsk(const std::string& mark);
std::string ReadChatPass(const std::string& json, std::string* why);
// Writing needs an account. site: use the website's sign-in, which YouTube takes in every chat.
// pass: from there, or empty. Then it is made from the mark of the chat, or the owner in case the mark does not say.
VideoAsk ChatSendAsk(const std::string& video, const std::string& mark, const std::string& owner, const std::string& text,
                     bool site, const std::string& pass);
// text: the message as YouTube shows it, if it was written. reason: for the user only, not for the log.
Written ReadChatSent(const std::string& json, int status, ChatText* text, std::string* reason);
