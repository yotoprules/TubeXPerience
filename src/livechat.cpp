#include <windows.h>
#include <objbase.h>
#include "json.h"
#include "livechat.h"

#define RUNS "(simpleText,runs(text,emoji(emojiId,isCustomEmoji,shortcuts)))"
#define AUTHOR "id,authorName.simpleText,authorPhoto.thumbnails.url,authorExternalChannelId," \
    "authorBadges.liveChatAuthorBadgeRenderer(icon.iconType,customThumbnail.thumbnails.url)"
#define TEXT_MESSAGE "liveChatTextMessageRenderer(" AUTHOR ",message" RUNS ")"
#define ITEM "(" TEXT_MESSAGE "," \
    "liveChatPaidMessageRenderer(" AUTHOR ",message" RUNS ",purchaseAmountText.simpleText,bodyBackgroundColor,bodyTextColor)," \
    "liveChatPaidStickerRenderer(" AUTHOR ",purchaseAmountText.simpleText,sticker.accessibility.accessibilityData.label," \
        "backgroundColor,moneyChipTextColor)," \
    "liveChatMembershipItemRenderer(" AUTHOR ",message" RUNS ",headerPrimaryText" RUNS ",headerSubtext" RUNS ")," \
    "liveChatSponsorshipsGiftPurchaseAnnouncementRenderer(id,authorExternalChannelId,header.liveChatSponsorshipsHeaderRenderer(" \
        "authorName.simpleText,authorPhoto.thumbnails.url,primaryText" RUNS "))," \
    "liveChatSponsorshipsGiftRedemptionAnnouncementRenderer(" AUTHOR ",message" RUNS ")," \
    "giftMessageViewModel(id,text.content,authorName.content,authorAvatar.avatarViewModel.image.sources.url)," \
    "liveChatViewerEngagementMessageRenderer(id,message" RUNS "))"

static std::string Quoted(const std::string& s) {
    std::string r = "\"";
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '"' || s[i] == '\\') r += '\\';
        if ((unsigned char)s[i] >= 32) r += s[i];
    }
    return r + "\"";
}

static VideoAsk Web(const char* path, const std::string& what, const char* mask) {
    VideoAsk a;
    a.path = path;
    a.what = what;
    a.mask = mask;
    a.web = true;
    return a;
}

VideoAsk ChatMarkAsk(const std::string& video) {
    return Web("next", "\"videoId\":" + Quoted(video),
        "contents.twoColumnWatchNextResults.conversationBar(liveChatRenderer(isReplay,continuations.reloadContinuationData."
        "continuation),conversationBarRenderer.availabilityMessage.messageRenderer.text(simpleText,runs.text))");
}

VideoAsk ChatAsk(const std::string& mark) {
    return Web("live_chat/get_live_chat", "\"continuation\":" + Quoted(mark),
        "continuationContents.liveChatContinuation(continuations,actions(addChatItemAction.item" ITEM
        ",replaceChatItemAction(targetItemId,replacementItem" ITEM "),removeChatItemAction.targetItemId,"
        "removeChatItemByAuthorAction.externalChannelId,addBannerToLiveChatCommand.bannerRenderer.liveChatBannerRenderer("
        "header.liveChatBannerHeaderRenderer.text(simpleText,runs.text),contents." TEXT_MESSAGE ")))");
}

std::string ReadChatMark(const std::string& json, std::string* why) {
    const char* b = JsonGet(JsonGet(JsonGet(json.c_str(), "contents"), "twoColumnWatchNextResults"), "conversationBar");
    *why = JsonText(JsonGet(JsonGet(JsonGet(JsonGet(b, "conversationBarRenderer"), "availabilityMessage"), "messageRenderer"), "text"));
    const char* c = JsonGet(b, "liveChatRenderer");
    const char* replay = JsonGet(c, "isReplay");
    if (replay && *replay == 't') return std::string();
    return JsonString(JsonGet(JsonGet(JsonFirst(JsonGet(c, "continuations")), "reloadContinuationData"), "continuation"));
}

// ---------------------------------------------------------------- YouTube's marks

static int SixBits(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
}

// Base64 of either kind, up to the first character that does not belong to it.
static std::string Decoded(const char* p) {
    std::string r;
    unsigned v = 0;
    for (int bits = 0, d; (d = SixBits(*p)) >= 0; p++) {
        v = v << 6 | d;
        if ((bits += 6) >= 8) r += (char)(v >> (bits -= 8));
    }
    return r;
}

std::string AllChatMark(const std::string& mark) {
    // Field 16 says which messages: its field 1 is 4 for the top chat and 1 for all. It is at the end.
    std::string m = Decoded(mark.c_str());
    size_t p = m.rfind("\x82\x01");
    if (p == std::string::npos || p + 4 >= m.size() || m[p + 3] != 8 || m[p + 4] != 4) return mark;
    m[p + 4] = 1;
    return Base64(m);
}

// The mark holds a second one in Base64, and that holds "5: { 1: channel, 2: video }".
static std::string ChannelIn(const std::string& mark) {
    std::string m = Decoded(mark.c_str());
    size_t p = m.find("\x1A");
    while (p != std::string::npos && m.compare(p + 2, 3, "Cik") != 0) p = m.find("\x1A", p + 1);
    if (p == std::string::npos) return std::string();
    std::string in = Decoded(m.c_str() + p + 2);
    p = in.find("\x0A\x18UC");
    return p == std::string::npos || p + 26 > in.size() ? std::string() : in.substr(p + 2, 24);
}

// ---------------------------------------------------------------- reading

// Usual emoji come as themselves. A channel's own are pictures, and are written as their name, ":wave:".
static std::string Runs(const char* p) {
    if (const char* t = JsonGet(p, "simpleText")) return JsonString(t);
    std::string s;
    for (const char* r = JsonFirst(JsonGet(p, "runs")); r; r = JsonNext(r)) {
        const char* e = JsonGet(r, "emoji");
        if (!e) { s += JsonString(JsonGet(r, "text")); continue; }
        const char* own = JsonGet(e, "isCustomEmoji");
        if (!own || *own != 't') { s += JsonString(JsonGet(e, "emojiId")); continue; }
        std::string name = JsonString(JsonFirst(JsonGet(e, "shortcuts")));
        if (name.compare(0, 2, ":_") == 0) name.erase(1, 1);
        if (!s.empty() && s[s.size() - 1] != ' ') s += ' ';
        s += name + " ";
    }
    return s;
}

static std::string Photo(const char* p) {
    std::string url = JsonString(JsonGet(JsonFirst(JsonGet(p, "thumbnails")), "url"));
    return url.compare(0, 2, "//") == 0 ? "https:" + url : url;
}

static unsigned Color(const char* p) { return p ? strtoul(*p == '"' ? p + 1 : p, NULL, 10) & 0xFFFFFF : 0; }

static bool ReadItem(const char* item, ChatText* t) {
    *t = ChatText();
    const char* c = JsonGet(item, "liveChatTextMessageRenderer");
    if (c) t->text = Runs(JsonGet(c, "message"));
    else if ((c = JsonGet(item, "liveChatPaidMessageRenderer")) != NULL) {
        t->paid = true;
        t->note = JsonText(JsonGet(c, "purchaseAmountText"));
        t->text = Runs(JsonGet(c, "message"));
        t->back = Color(JsonGet(c, "bodyBackgroundColor"));
        t->ink = Color(JsonGet(c, "bodyTextColor"));
    } else if ((c = JsonGet(item, "liveChatPaidStickerRenderer")) != NULL) {
        t->paid = true;
        t->note = JsonText(JsonGet(c, "purchaseAmountText"));
        t->text = JsonString(JsonGet(JsonGet(JsonGet(JsonGet(c, "sticker"), "accessibility"), "accessibilityData"), "label"));
        t->back = Color(JsonGet(c, "backgroundColor"));
        t->ink = Color(JsonGet(c, "moneyChipTextColor"));
    } else if ((c = JsonGet(item, "liveChatMembershipItemRenderer")) != NULL) {
        t->note = Runs(JsonGet(c, "headerPrimaryText"));
        std::string more = Runs(JsonGet(c, "headerSubtext"));
        if (t->note.empty()) t->note = more;
        t->text = Runs(JsonGet(c, "message"));
    } else if ((c = JsonGet(item, "liveChatSponsorshipsGiftRedemptionAnnouncementRenderer")) != NULL) {
        t->text = Runs(JsonGet(c, "message"));
    } else if ((c = JsonGet(item, "liveChatViewerEngagementMessageRenderer")) != NULL) {
        t->text = Runs(JsonGet(c, "message"));
        t->id = JsonString(JsonGet(c, "id"));
        return !t->text.empty() && !t->id.empty();
    } else if ((c = JsonGet(item, "liveChatSponsorshipsGiftPurchaseAnnouncementRenderer")) != NULL) {
        const char* h = JsonGet(JsonGet(c, "header"), "liveChatSponsorshipsHeaderRenderer");
        t->name = JsonText(JsonGet(h, "authorName"));
        t->photo = Photo(JsonGet(h, "authorPhoto"));
        t->text = Runs(JsonGet(h, "primaryText"));
        t->who = CHAT_MEMBER;
    } else if ((c = JsonGet(item, "giftMessageViewModel")) != NULL) {
        t->name = JsonString(JsonGet(JsonGet(c, "authorName"), "content"));
        t->text = JsonString(JsonGet(JsonGet(c, "text"), "content"));
        t->photo = JsonString(JsonGet(JsonFirst(JsonGet(JsonGet(JsonGet(JsonGet(c, "authorAvatar"), "avatarViewModel"),
                                                                "image"), "sources")), "url"));
    } else return false;
    t->id = JsonString(JsonGet(c, "id"));
    t->author = JsonString(JsonGet(c, "authorExternalChannelId"));
    if (t->name.empty()) t->name = JsonText(JsonGet(c, "authorName"));
    if (t->photo.empty()) t->photo = Photo(JsonGet(c, "authorPhoto"));
    for (const char* b = JsonFirst(JsonGet(c, "authorBadges")); b; b = JsonNext(b)) {
        const char* r = JsonGet(b, "liveChatAuthorBadgeRenderer");
        std::string icon = JsonString(JsonGet(JsonGet(r, "icon"), "iconType"));
        ChatWho who = icon == "OWNER" ? CHAT_OWNER : icon == "MODERATOR" ? CHAT_MODERATOR :
                      JsonGet(r, "customThumbnail") ? CHAT_MEMBER : CHAT_VIEWER;
        if (who > t->who) t->who = who;
    }
    return !t->id.empty() && (!t->text.empty() || !t->note.empty());
}

bool ReadChat(const std::string& json, ChatPart* part) {
    const char* l = JsonGet(json.c_str(), "continuationContents");
    if (!l) return *JsonBlank(json.c_str()) == '{' && !JsonGet(json.c_str(), "error");     // the chat is over
    if ((l = JsonGet(l, "liveChatContinuation")) == NULL) return false;
    const char* c = JsonFirst(JsonGet(l, "continuations"));
    static const char* const kinds[] = { "invalidationContinuationData", "timedContinuationData", "reloadContinuationData" };
    for (int i = 0; i < 3 && part->next.empty(); i++) part->next = JsonString(JsonGet(JsonGet(c, kinds[i]), "continuation"));
    for (const char* a = JsonFirst(JsonGet(l, "actions")); a; a = JsonNext(a)) {
        ChatEvent e;
        const char* k;
        if ((k = JsonGet(a, "addChatItemAction")) != NULL) {
            e.kind = CHAT_ADD;
            if (!ReadItem(JsonGet(k, "item"), &e.text)) continue;
        } else if ((k = JsonGet(a, "replaceChatItemAction")) != NULL) {
            e.kind = CHAT_REPLACE;
            e.id = JsonString(JsonGet(k, "targetItemId"));
            if (!ReadItem(JsonGet(k, "replacementItem"), &e.text)) continue;
        } else if ((k = JsonGet(a, "removeChatItemAction")) != NULL) {
            e.kind = CHAT_REMOVE;
            e.id = JsonString(JsonGet(k, "targetItemId"));
        } else if ((k = JsonGet(a, "removeChatItemByAuthorAction")) != NULL) {
            e.kind = CHAT_REMOVE_AUTHOR;
            e.id = JsonString(JsonGet(k, "externalChannelId"));
        } else if ((k = JsonGet(JsonGet(JsonGet(a, "addBannerToLiveChatCommand"), "bannerRenderer"), "liveChatBannerRenderer")) != NULL) {
            e.kind = CHAT_ADD;
            if (!ReadItem(JsonGet(k, "contents"), &e.text)) continue;
            e.text.note = JsonText(JsonGet(JsonGet(JsonGet(k, "header"), "liveChatBannerHeaderRenderer"), "text"));
            e.text.id += "-pinned";    // the message itself can come too
        } else continue;
        if (e.kind != CHAT_ADD && e.id.empty()) continue;
        part->events.push_back(e);
    }
    return true;
}

// ---------------------------------------------------------------- writing

VideoAsk ChatPassAsk(const std::string& mark) {
    VideoAsk a;
    a.path = "live_chat/get_live_chat";
    a.what = "\"continuation\":" + Quoted(mark);
    a.site = true;
    return a;
}

std::string ReadChatPass(const std::string& json, std::string* why) {
    static const char pass[] = "\"sendLiveChatMessageEndpoint\":", no[] = "\"liveChatRestrictedParticipationRenderer\":";
    if (const char* p = strstr(json.c_str(), pass)) return JsonString(JsonGet(p + sizeof pass - 1, "params"));
    if (const char* p = strstr(json.c_str(), no)) *why = JsonText(JsonGet(p + sizeof no - 1, "message"));
    return std::string();
}

// What the website sends along for one message.
static std::string MadePass(const std::string& video, const std::string& mark, const std::string& owner) {
    std::string channel = ChannelIn(mark), ids, in, m;
    Field(&ids, 1, channel.empty() ? owner : channel);
    Field(&ids, 2, video);
    Field(&in, 5, ids);
    Field(&m, 1, in);
    m += "\x10\x01\x18\x04";           // as the website: 1 and 4 say where it was written
    // YouTube wants this in Base64 twice. The outer one goes without the signs for web addresses.
    std::string twice = Base64(Base64(m));
    for (size_t p; (p = twice.find('%')) != std::string::npos; )
        twice.replace(p, 3, twice[p + 2] == 'D' ? "=" : twice[p + 2] == 'B' ? "+" : "/");
    return twice;
}

VideoAsk ChatSendAsk(const std::string& video, const std::string& mark, const std::string& owner, const std::string& text,
                     bool site, const std::string& pass) {
    VideoAsk a;
    a.path = "live_chat/send_message";
    GUID g = {};
    CoCreateGuid(&g);
    char id[40];
    wsprintfA(id, "%08lx-%04x-4%03x-%04x-%08lx%04x", g.Data1, g.Data2, g.Data3 & 0xFFF, (g.Data4[0] & 0x3F) << 8 | 0x8000 | g.Data4[1],
              *(DWORD*)(g.Data4 + 2), *(WORD*)(g.Data4 + 6));
    a.what = "\"clientMessageId\":" + Quoted(id) + ",\"params\":" + Quoted(pass.empty() ? MadePass(video, mark, owner) : pass) + ",\"richMessage\":{\"textSegments\":[{\"text\":" + Quoted(text) + "}]}";
    a.site = site;
    return a;
}

Written ReadChatSent(const std::string& json, int status, ChatText* text, std::string* reason) {
    const char* p = json.c_str();
    if (status >= 400 && status < 500) {
        const char* e = JsonGet(p, "error");
        *reason = JsonString(JsonGet(e, "message"));
        // What YouTube says to a sign-in with a TV code in most chats: it only wants the website's.
        return JsonString(JsonGet(e, "status")) == "FAILED_PRECONDITION" ? WRITE_ELSEWHERE : WRITE_REFUSED;
    }
    if (status != 200) return WRITE_UNSURE;    // it may have arrived although no proper answer came back
    for (const char* a = JsonFirst(JsonGet(p, "actions")); a; a = JsonNext(a))
        if (ReadItem(JsonGet(JsonGet(a, "addChatItemAction"), "item"), text)) return WRITTEN;
    if (const char* t = JsonGet(p, "timeoutDurationUsec")) {
        std::string us = *t == '"' ? JsonString(t) : std::string(t, JsonSkip(t) - t);
        *reason = "you cannot write here for another " + (us.size() > 6 ? us.substr(0, us.size() - 6) : "1") + " seconds";
        return WRITE_REFUSED;
    }
    if (strstr(p, "\"runAttestationCommand\":")) {
        *reason = "YouTube wants to check first that you are no robot. Please write one message on its website";
        return WRITE_REFUSED;
    }
    static const char mark[] = "\"errorText\":";
    const char* e = strstr(p, mark);
    if (e) *reason = JsonText(e + sizeof mark - 1);
    return e || JsonGet(p, "errorMessage") ? WRITE_REFUSED : WRITE_UNSURE;
}
