#ifndef PORTAL_FORM_PARSER_H
#define PORTAL_FORM_PARSER_H

/**
 * PortalFormParser - streaming HTML form extractor for captive portals.
 *
 * Feed the HTTP body chunk by chunk; the parser never buffers the page. It
 * keeps the <form> with the most <input> fields and fills whatever that form
 * asks for. A terms-only portal serves just termsOfUse + hidden
 * connect=true; the credential rules apply when such fields are present:
 *
 *   emailAddress / e-mail-ish text fields -> login
 *   code / password fields               -> portal password (empty: as served)
 *   checkboxes / radios                  -> their value, or "on"
 *   submit buttons dropped, except "accept" (pfSense second stage)
 *   hidden fields kept as served
 *
 * Header-only, no Arduino dependency: unit-tested on the host.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>
#include "HttpUtils.h"

namespace portal {

enum {
    MAX_INPUTS = 6,
    NAME_LEN   = 32,
    TYPE_LEN   = 12,
    VALUE_LEN  = 128,   // redirurl values on pfSense are long
    ACTION_LEN = 200,
    TAG_LEN    = 16
};

struct Input {
    char name[NAME_LEN];
    char type[TYPE_LEN];
    char value[VALUE_LEN];
    bool keep;
};

struct Form {
    char action[ACTION_LEN];
    bool post;
    uint8_t count;
    Input inputs[MAX_INPUTS];

    void clear() { memset(this, 0, sizeof(*this)); }

    const Input* find(const char* name) const {
        for (uint8_t i = 0; i < count; i++) {
            if (strcmp(inputs[i].name, name) == 0) return &inputs[i];
        }
        return nullptr;
    }
};

class FormParser {
public:
    FormParser() { reset(); }

    void reset() {
        _state = TEXT;
        _tagLen = _attrNameLen = _attrValLen = 0;
        _quote = 0;
        _closing = false;
        _inForm = false;
        _hasBest = false;
        _dash = 0;
        _cur.clear();
        _best.clear();
        clearAttrs();
    }

    void feed(const char* data, size_t len) {
        for (size_t i = 0; i < len; i++) step(data[i]);
    }

    /** Call when the body is complete (handles pages with an unclosed <form>). */
    void finish() {
        if (_inForm) endForm();
    }

    bool hasForm() const { return _hasBest && _best.count > 0; }
    const Form& form() const { return _best; }

    /** Fill the best form with credentials. Empty login/password leave fields as served. */
    void fill(const char* login, const char* password) {
        Form& f = _best;
        for (uint8_t i = 0; i < f.count; i++) {
            Input& in = f.inputs[i];
            in.keep = true;
            if (strcmp(in.type, "submit") == 0 || strcmp(in.type, "button") == 0 ||
                strcmp(in.type, "image") == 0 || strcmp(in.type, "reset") == 0) {
                in.keep = (strcmp(in.name, "accept") == 0);
                continue;
            }
            if (strcmp(in.name, "emailAddress") == 0) {
                setValue(in, login);
            } else if (strcmp(in.name, "code") == 0) {
                setValue(in, password);
            } else if (strcmp(in.name, "termsOfUse") == 0) {
                if (!in.value[0]) setValue(in, "on");
            } else if ((strcmp(in.type, "email") == 0 || strcmp(in.type, "text") == 0) &&
                       looksLikeLogin(in.name)) {
                setValue(in, login);
            } else if (strcmp(in.type, "password") == 0) {
                setValue(in, password);
            } else if (strcmp(in.type, "checkbox") == 0 || strcmp(in.type, "radio") == 0) {
                if (!in.value[0]) setValue(in, "on");
            }
        }
    }

    /** Build the url-encoded body from the kept inputs. Returns false if out is too small. */
    bool buildBody(char* out, size_t outLen) const {
        if (outLen == 0) return false;
        out[0] = 0;
        bool first = true;
        for (uint8_t i = 0; i < _best.count; i++) {
            const Input& in = _best.inputs[i];
            if (!in.keep) continue;
            if (!first) {
                if (strlen(out) + 2 > outLen) return false;
                strcat(out, "&");
            }
            first = false;
            if (!httputil::urlEncodeAppend(out, outLen, in.name)) return false;
            if (strlen(out) + 2 > outLen) return false;
            strcat(out, "=");
            if (!httputil::urlEncodeAppend(out, outLen, in.value)) return false;
        }
        return true;
    }

    /** True when the form looks like pfSense's second stage ("accept" / "auth_user"). */
    bool isSecondStage() const {
        return hasForm() && (_best.find("accept") || _best.find("auth_user"));
    }

private:
    enum State {
        TEXT, TAG_START, BANG, COMMENT, TAG_NAME, ATTRS,
        ATTR_NAME, ATTR_AFTER_NAME, ATTR_VALUE_START, ATTR_VALUE_Q, ATTR_VALUE_UQ
    };

    State _state;
    char _tag[TAG_LEN];
    uint8_t _tagLen;
    bool _closing;
    char _attrName[16];
    uint8_t _attrNameLen;
    char _attrVal[VALUE_LEN + ACTION_LEN];  // raw value before entity decoding
    uint16_t _attrValLen;
    char _quote;
    uint8_t _dash;

    // attributes of the tag being read
    char _aAction[ACTION_LEN];
    char _aName[NAME_LEN];
    char _aType[TYPE_LEN];
    char _aValue[VALUE_LEN];
    bool _aPost;

    Form _cur;
    Form _best;
    bool _inForm;
    bool _hasBest;

    static bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }

    static bool looksLikeLogin(const char* name) {
        char lower[NAME_LEN];
        size_t i = 0;
        for (; name[i] && i < NAME_LEN - 1; i++) lower[i] = (char)tolower((unsigned char)name[i]);
        lower[i] = 0;
        static const char* const keys[] = { "email", "user", "login", "auth", "identity" };
        for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); k++) {
            if (strstr(lower, keys[k])) return true;
        }
        return false;
    }

    static void setValue(Input& in, const char* v) {
        if (!v || !v[0]) return;   // nothing configured: keep the served value
        httputil::copyStr(in.value, sizeof(in.value), v);
    }

    void clearAttrs() {
        _aAction[0] = _aName[0] = _aType[0] = _aValue[0] = 0;
        _aPost = false;
    }

    void step(char c) {
        switch (_state) {
        case TEXT:
            if (c == '<') { _state = TAG_START; _tagLen = 0; _closing = false; clearAttrs(); }
            break;

        case TAG_START:
            if (c == '!') { _state = BANG; _dash = 0; }
            else if (c == '/') { _closing = true; _state = TAG_NAME; }
            else if (isalpha((unsigned char)c)) { _state = TAG_NAME; addTagChar(c); }
            else _state = TEXT;
            break;

        case BANG:
            // "<!--" opens a comment, anything else ("<!DOCTYPE") ends at '>'
            if (c == '-' && _dash < 2) { _dash++; if (_dash == 2) { _state = COMMENT; _dash = 0; } }
            else if (c == '>') _state = TEXT;
            else _dash = 0xFF;  // not a comment, wait for '>'
            break;

        case COMMENT:
            if (c == '-') { if (_dash < 2) _dash++; }
            else if (c == '>' && _dash >= 2) { _state = TEXT; _dash = 0; }
            else _dash = 0;
            break;

        case TAG_NAME:
            if (isalnum((unsigned char)c) || c == '-') addTagChar(c);
            else if (c == '>') { tagComplete(); _state = TEXT; }
            else if (c == '/') { /* self-closing, handled at '>' */ }
            else { _state = ATTRS; }
            break;

        case ATTRS:
            if (c == '>') { tagComplete(); _state = TEXT; }
            else if (isSpace(c) || c == '/') { /* skip */ }
            else { _attrNameLen = 0; addAttrNameChar(c); _state = ATTR_NAME; }
            break;

        case ATTR_NAME:
            if (c == '=') { _attrValLen = 0; _state = ATTR_VALUE_START; }
            else if (c == '>') { commitAttr(); tagComplete(); _state = TEXT; }
            else if (isSpace(c)) { _state = ATTR_AFTER_NAME; }
            else if (c == '/') { commitAttr(); _state = ATTRS; }
            else addAttrNameChar(c);
            break;

        case ATTR_AFTER_NAME:
            if (c == '=') { _attrValLen = 0; _state = ATTR_VALUE_START; }
            else if (c == '>') { commitAttr(); tagComplete(); _state = TEXT; }
            else if (isSpace(c)) { /* keep waiting */ }
            else { commitAttr(); _attrNameLen = 0; addAttrNameChar(c); _state = ATTR_NAME; }
            break;

        case ATTR_VALUE_START:
            if (isSpace(c)) { /* skip */ }
            else if (c == '"' || c == '\'') { _quote = c; _state = ATTR_VALUE_Q; }
            else if (c == '>') { commitAttr(); tagComplete(); _state = TEXT; }
            else { addAttrValChar(c); _state = ATTR_VALUE_UQ; }
            break;

        case ATTR_VALUE_Q:
            if (c == _quote) { commitAttr(); _state = ATTRS; }
            else addAttrValChar(c);
            break;

        case ATTR_VALUE_UQ:
            if (c == '>') { commitAttr(); tagComplete(); _state = TEXT; }
            else if (isSpace(c)) { commitAttr(); _state = ATTRS; }
            else addAttrValChar(c);
            break;
        }
    }

    void addTagChar(char c) {
        if (_tagLen < TAG_LEN - 1) _tag[_tagLen++] = (char)tolower((unsigned char)c);
        _tag[_tagLen] = 0;
    }

    void addAttrNameChar(char c) {
        if (_attrNameLen < sizeof(_attrName) - 1) _attrName[_attrNameLen++] = (char)tolower((unsigned char)c);
        _attrName[_attrNameLen] = 0;
    }

    void addAttrValChar(char c) {
        if (_attrValLen < sizeof(_attrVal) - 1) _attrVal[_attrValLen++] = c;
        _attrVal[_attrValLen] = 0;
    }

    /** Copy raw attribute text into dst, decoding the common HTML entities. */
    static void decodeInto(char* dst, size_t dstLen, const char* src) {
        size_t o = 0;
        for (const char* p = src; *p && o + 1 < dstLen; ) {
            if (*p == '&') {
                static const struct { const char* ent; char ch; } ents[] = {
                    { "&amp;", '&' }, { "&quot;", '"' }, { "&lt;", '<' }, { "&gt;", '>' },
                    { "&#39;", '\'' }, { "&apos;", '\'' }, { "&#x27;", '\'' }
                };
                bool done = false;
                for (size_t k = 0; k < sizeof(ents) / sizeof(ents[0]); k++) {
                    size_t n = strlen(ents[k].ent);
                    if (strncmp(p, ents[k].ent, n) == 0) { dst[o++] = ents[k].ch; p += n; done = true; break; }
                }
                if (done) continue;
            }
            dst[o++] = *p++;
        }
        dst[o] = 0;
    }

    void commitAttr() {
        _attrName[_attrNameLen] = 0;
        _attrVal[_attrValLen] = 0;
        if (strcmp(_attrName, "action") == 0)      decodeInto(_aAction, sizeof(_aAction), _attrVal);
        else if (strcmp(_attrName, "method") == 0) _aPost = httputil::ieq(_attrVal, "post");
        else if (strcmp(_attrName, "name") == 0)   decodeInto(_aName, sizeof(_aName), _attrVal);
        else if (strcmp(_attrName, "type") == 0) {
            decodeInto(_aType, sizeof(_aType), _attrVal);
            for (char* c = _aType; *c; c++) *c = (char)tolower((unsigned char)*c);
        }
        else if (strcmp(_attrName, "value") == 0)  decodeInto(_aValue, sizeof(_aValue), _attrVal);
        _attrNameLen = 0;
        _attrValLen = 0;
    }

    void tagComplete() {
        _tag[_tagLen] = 0;
        if (_closing) {
            if (strcmp(_tag, "form") == 0 && _inForm) endForm();
            return;
        }
        if (strcmp(_tag, "form") == 0) {
            if (_inForm) endForm();
            _cur.clear();
            httputil::copyStr(_cur.action, sizeof(_cur.action), _aAction);
            _cur.post = _aPost;
            _inForm = true;
        } else if (strcmp(_tag, "input") == 0 && _inForm) {
            if (!_aName[0] || _cur.count >= MAX_INPUTS) return;
            Input& in = _cur.inputs[_cur.count++];
            httputil::copyStr(in.name, sizeof(in.name), _aName);
            httputil::copyStr(in.type, sizeof(in.type), _aType[0] ? _aType : "text");
            httputil::copyStr(in.value, sizeof(in.value), _aValue);
            in.keep = true;
        }
    }

    void endForm() {
        _inForm = false;
        if (!_hasBest || _cur.count > _best.count) {
            _best = _cur;
            _hasBest = true;
        }
    }
};

} // namespace portal

#endif // PORTAL_FORM_PARSER_H
