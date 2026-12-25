#include "Command.hpp"
#include <limits>
namespace sjtu {
namespace {
    Motion TextObjectToMotion(char tag, char obj) {
        bool inner = (tag == 'i');
        switch(obj) {
            case 'w': return inner ? Motion::InnerWord : Motion::AWord; 
            case 'W': return inner ? Motion::InnerWORD : Motion::AWORD; 
            case 's': return inner ? Motion::InnerSentence : Motion::ASentence; 
            case 'p': return inner ? Motion::InnerParagraph : Motion::AParagraph; 
            case 'b': case '(': case ')': return inner ? Motion::InnerParen : Motion::AParen;
            case '[': case ']': return inner ? Motion::InnerBracket : Motion::ABracket;
            case 'B': case '{': case '}': return inner ? Motion::InnerBrace : Motion::ABrace;
            case '<': case '>': return inner ? Motion::InnerAngle : Motion:: AAngle;
            case '"': case '\'': case '`': return inner ? Motion::InnerQuote : Motion::AQuote;
            default: return Motion::InnerWord;
        }
    }
    bool MotionIsLinewise(Motion m) {
        switch(m) {
            case Motion::Up:
            case Motion::Down:
            case Motion::FileStart:
            case Motion::FileEnd:
                return true;
            default:
                return false;
        }
    }
}
/*
EditorAction NormalModeParser::Feed(KeyEvent key) {
    //根据传入的key生成Action,在Basic部分中你应该直接调用GenerateMotion
    if (key.code_ == KeyCode::Escape) {
        return {};
    }


    if (key.code_ == KeyCode::Character) {
        auto value = key.value_;
        switch (value) {
            case 'h':
                return GenerateMotion(Motion::Left);
            case 'j':
                return GenerateMotion(Motion::Down);
            case 'k':
                return GenerateMotion(Motion::Up);
            case 'l':
                return GenerateMotion(Motion::Right);
            case 'i':
                return GenerateCommand(ActionKind::InsertBefore);
            case 'a':
                return GenerateCommand(ActionKind::InsertAfter);
            case ':':
                return GenerateCommand(ActionKind::EnterCommandLine);
        //你需要填写这里
        default:
            break;
        }
        return {};
    }

    //switch (key.code_) {
    //case KeyCode::ArrowLeft:
        //return GenerateMotion(Motion::Left);
    //case KeyCode::ArrowRight:
        //return GenerateMotion(Motion::Right);
    //case KeyCode::ArrowUp:
        //return GenerateMotion(Motion::Up);
    //case KeyCode::ArrowDown:
        //return GenerateMotion(Motion::Down);
    //default:
        //return {};
    //}
    //虽然不要求这些按键,但是我们给你的Terminal.hpp可以处理这些你键盘上的特殊按键并把他们放在了keycode里
    //在Vim中,它们对应着hjkl.


    return {};
} 
*/


EditorAction NormalModeParser::GenerateMotion(Motion motion) {
    return {ActionKind::Move, motion};
}

EditorAction NormalModeParser::GenerateCommand(ActionKind kind) {
    return {kind, std::nullopt};
}
// Advanced 
void NormalModeParser::ResetAll() { // 重置状态机
    count_accum_ = 0;
    has_explicit_count_ = false;
    pending_op_.reset();
    pending_reg_ = 0;
    prefix_ = Prefix::None;
    pending_count_ = 1;
}

size_t NormalModeParser::TakeCount() {
    size_t c = (count_accum_ == 0) ? 1 : count_accum_;
    has_explicit_count_ = (count_accum_ != 0);
    count_accum_ = 0;
    return c;
}

std::optional<Motion> NormalModeParser::TranslateMotion(char ch) { //本质翻译
    switch(ch) {
        case 'h': return Motion::Left;
        case 'j': return Motion::Down;
        case 'k': return Motion::Up;
        case 'l': return Motion::Right;

        case 'w': return Motion::WordForward;
        case 'W': return Motion::BigWordForward;
        case 'e': return Motion::WordEnd;
        case 'E': return Motion::BigWordEnd;
        case 'b': return Motion::WordBackward;
        case 'B': return Motion::BigWordBackward;
        case '0': return Motion::LineStart;
        case '^': return Motion::LineFirstNonBlank;
        case '$': return Motion::LineEnd;
        case 'G': return Motion::FileEnd;
        case '%': return Motion::MatchingBracket;
        default: return std::nullopt;
    }

    
}
EditorAction NormalModeParser::MakeMotion(Motion m, size_t count) {
    EditorAction a;
    a.kind_ = ActionKind::Move;
    a.motion_ = m;
    a.count_ = count;
    a.has_count_ = (count != 1) || has_explicit_count_;
    a.linewise_ = MotionIsLinewise(m);
    return a;
}

EditorAction NormalModeParser::MakeCommand(ActionKind kind, size_t count) {
    EditorAction a;
    a.kind_ = kind;
    a.count_ = count;
    a.has_count_ = has_explicit_count_;
    a.reg_ = pending_reg_;
    return a;
}
EditorAction NormalModeParser::TranslateCommand(char ch) {
    size_t count = TakeCount();
    EditorAction a;
    switch(ch) {
        case 'i': a = MakeCommand(ActionKind::InsertBefore, count); break;
        case 'a': a = MakeCommand(ActionKind::InsertAfter, count); break;
        case ':': a = MakeCommand(ActionKind::EnterCommandLine, count); break;
        // ...
        // x/X/~/J/p/P/u/Ctrl-r/v
        case 'x': a = MakeCommand(ActionKind::DeleteChar, count); break;
        case 'X': a = MakeCommand(ActionKind::DeleteCharBackward, count); break;
        case 'J': a = MakeCommand(ActionKind::JoinLines, count); break;
        case '~': a = MakeCommand(ActionKind::ToggleCase, count); break;
        case 'o': a = MakeCommand(ActionKind::InsertLineBelow, count); break;
        case 'O': a = MakeCommand(ActionKind::InsertLineAbove, count); break;
        case 'I': a = MakeCommand(ActionKind::InsertAtLineStart, count); break;
        case 'A': a = MakeCommand(ActionKind::InsertAtLineEnd, count); break;
        case 'p': {
            a = MakeCommand(ActionKind::Put, count);
            a.ch_ = 'p';
            break;
        }
        case 'P': {
            a = MakeCommand(ActionKind::Put, count);
            a.ch_ = 'P';
            break;
        }

        case '/': a = MakeCommand(ActionKind::SearchForward, count); break;
        case '?': a = MakeCommand(ActionKind::SearchBackward, count); break;
        case 'n': a = MakeCommand(ActionKind::SearchNext, count); break;
        case 'N': a = MakeCommand(ActionKind::SearchPrev, count); break;
        case 'D': {
            a = MakeCommand(ActionKind::Delete, count);
            a.motion_ = Motion::LineEnd;
            a.linewise_ = false;
            break;
        }
        case 'C': {
            a = MakeCommand(ActionKind::Change, count);
            a.motion_ = Motion::LineEnd;
            a.linewise_ = false;
            break;
        }
        case 'Y': {
            a = MakeCommand(ActionKind::Yank, count);
            a.linewise_ = true;
            a.has_count_ = has_explicit_count_;
            break;
        }
        case 'Q': {
            a = MakeCommand(ActionKind::ReplayLastMacro, count);
            break;
        }
        case 'u':
            a = MakeCommand(ActionKind::Undo, count);
            break;
        case 'U':
            a = MakeCommand(ActionKind::UndoLine, count);
            break;
        case '\x12':
            a = MakeCommand(ActionKind::Redo, count);
            break;
        case '\x05': a = MakeCommand(ActionKind::ScrollDown, count); break;
        case '\x19': a = MakeCommand(ActionKind::ScrollUp, count); break;
        case '\x04': a = MakeCommand(ActionKind::ScrollHalfDown, count); break;
        case '\x15': a = MakeCommand(ActionKind::ScrollHalfUp, count); break;
        case '.': a = MakeCommand(ActionKind::Repeat, count); break;
        default:
            ResetAll();
            return {};
    }
    ResetAll();
    return a;
}
EditorAction NormalModeParser::Feed(KeyEvent key) {
    // 1) ESC: 清空所有 pending
    if(key.code_ == KeyCode::Escape) {
        ResetAll();
        return {};
    }
    // 2)
    if(key.code_ != KeyCode::Character) {
        if(prefix_ == Prefix::Replace ||
           prefix_ == Prefix::Macro ||
           prefix_ == Prefix::MacroPlay ||
           prefix_ == Prefix::Mark ||
           prefix_ == Prefix::MarkJump ||
           prefix_ == Prefix::Register ||
           prefix_ == Prefix::G) {
            ResetAll();
            return {};
        }
        if(pending_op_.has_value() || prefix_ != Prefix::None || count_accum_ > 0) {
            return {};
        }
        switch(key.code_) {
            case KeyCode::ArrowLeft: return MakeMotion(Motion::Left, 1);
            case KeyCode::ArrowRight: return MakeMotion(Motion::Right, 1);
            case KeyCode::ArrowUp: return MakeMotion(Motion::Up, 1);
            case KeyCode::ArrowDown: return MakeMotion(Motion::Down, 1);
            case KeyCode::Delete: return MakeCommand(ActionKind::DeleteChar, 1);
            default: return {};
        }
    }

    char ch = key.value_;
    //应该先 replace 前缀
    if(prefix_ == Prefix::Replace) {
        prefix_ = Prefix::None;
        EditorAction a; 
        a.kind_ = ActionKind::ReplaceChar;
        a.ch_ = ch;
        a.count_ = TakeCount();
        a.has_count_ = has_explicit_count_;
        return a;
    }
    if(prefix_ == Prefix::Macro) {
        prefix_ = Prefix::None;
        if(ch >= 'a' && ch <= 'z') {
            count_accum_ = 0;
            EditorAction a;
            a.kind_ = ActionKind::StartRecord;
            a.ch_ = ch;
            return a;
        }
        ResetAll();
        return {};
    }
    if(prefix_ == Prefix::MacroPlay) {
        prefix_ = Prefix::None;
        if(ch >= 'a' && ch <= 'z') {
            size_t count = TakeCount();
            EditorAction a;
            a.kind_ = ActionKind::ReplayMacro;
            a.ch_ = ch;
            a.count_ = count;
            a.has_count_ = has_explicit_count_;
            return a;
        }
        ResetAll();
        return {};
    }
    if((ch == 'i' || ch == 'a') && (pending_op_.has_value() || visual_active_)) {
        textobject_tag_ = (ch == 'i') ? 'i' : 'a';
        return {};
    }
    if(textobject_tag_ != 0 && pending_op_.has_value()) {
        char tag = textobject_tag_;
        textobject_tag_ = 0;
        Motion m = TextObjectToMotion(tag, ch);
        size_t cnt = TakeCount();
        bool had_count_ = has_explicit_count_;
        EditorAction a;
        a.kind_ = *pending_op_;
        a.motion_ = m;
        a.reg_ = pending_reg_;
        a.count_ = pending_count_ * cnt;
        a.has_count_ = has_pending_count_ || had_count_;
        a.linewise_ = false;
        a.ch_ = ch;
        ResetAll();
        return a;
    }
    if(textobject_tag_ != 0 && visual_active_ && !pending_op_.has_value()) {
        char tag = textobject_tag_;
        textobject_tag_ = 0;
        size_t count = TakeCount();
        bool had_count = has_explicit_count_;
        Motion m = TextObjectToMotion(tag, ch);
        EditorAction a;
        a.kind_ = ActionKind::Move;
        a.motion_ = m;
        a.count_ = count;
        a.has_count_ = had_count;
        a.linewise_ = false;
        a.ch_ = ch;
        ResetAll();
        return a;
    }
    if(ch == 'v' || ch == 'V') {
        size_t count = TakeCount();
        if(pending_op_.has_value()) {
            ResetAll();
            return {};
        }
        EditorAction a;
        a.kind_ = (ch == 'V') ? ActionKind::EnterVisualLine : ActionKind::EnterVisual;
        a.count_ = count;
        a.has_count_ = has_explicit_count_;
        ResetAll();
        return a;
    }
    if(ch == 'o' && visual_active_) {
        ResetAll();
        EditorAction a;
        a.kind_ = ActionKind::SwapVisual;
        return a;
    }
    // 数字积累，特判 0 
    if((ch >= '1' && ch <= '9') || ((ch == '0') && count_accum_ > 0)) {
        const size_t digit = static_cast<size_t>(ch - '0');
        // const size_t max = 1000000;
        const size_t max = std::numeric_limits<size_t>::max();
        if(count_accum_ > (max - digit) / 10) {
            count_accum_ = max;
        } else {
            count_accum_ = count_accum_ * 10 + digit;
        }
        return {};
    }
    
    

    if(prefix_ == Prefix::Register) {
        pending_reg_ = (ch >= 'a' && ch <= 'z') ? ch : 0;
        prefix_ = Prefix::None;
        return {};
    }

    if(prefix_ == Prefix::G) {
        prefix_ = Prefix::None;
        std::optional<Motion> m;
        if(ch == 'g') m = Motion::FileStart;
        else if(ch == 'e') m = Motion::WordEndBackward;
        else if(ch == 'E') m = Motion::BigWordEndBackward;
        if(!m.has_value()) {
            ResetAll();
            return {};
        }
        const bool had_motion_count = (count_accum_ != 0);
        size_t motion_count = TakeCount();
        if(pending_op_.has_value()) {
            
            size_t total = pending_count_ * motion_count;
            EditorAction a;
            a.kind_ = *pending_op_;
            a.motion_ = *m;
            a.reg_ = pending_reg_;
            a.count_ = total;
            a.linewise_ = MotionIsLinewise(*m);
            if(*m == Motion::MatchingBracket && (has_pending_count_ || had_motion_count))
                a.linewise_ = true;
            a.has_count_ = has_pending_count_ || had_motion_count;
            ResetAll();
            return a;
        }
        EditorAction a = MakeMotion(*m, motion_count);
        a.has_count_ = has_explicit_count_;
        ResetAll();
        return a;
        
    }
    if(prefix_ == Prefix::Z) {
        prefix_ = Prefix::None;
        ResetAll();
        EditorAction a;
        if(ch == 't') { a.kind_ = ActionKind::ScrollTop; return a; }
        if(ch == 'z') { a.kind_ = ActionKind::ScrollCenter; return a; }
        if(ch == 'b') { a.kind_ = ActionKind::ScrollBottom; return a; }
        return {}; 
    }

    if(prefix_ == Prefix::Mark) {
        prefix_ = Prefix::None;
        count_accum_ = 0;
        EditorAction a;
        a.kind_ = ActionKind::SetMark;
        a.ch_ = ch;
        ResetAll();
        return a;
    }
    if(prefix_ == Prefix::MarkJump) {
        prefix_ = Prefix::None;
        size_t count = TakeCount();
        const bool had_count = has_explicit_count_;
        if(pending_op_.has_value()) {
            EditorAction a;
            a.kind_ = *pending_op_;
            a.motion_ = Motion::Mark;
            a.reg_ = pending_reg_;
            a.count_ = pending_count_ * count;
            a.has_count_ = has_pending_count_ || had_count;
            a.linewise_ = false;
            a.ch_ = ch;
            ResetAll();
            return a;
        }
        EditorAction a;
        a.kind_ = ActionKind::Move;
        a.motion_ = Motion::Mark;
        a.count_ = count;
        a.has_count_ = had_count;
        a.ch_ = ch;
        ResetAll();
        return a;
    }
    // 5) 起始前缀
    if(ch == 'z') { prefix_ = Prefix::Z; return {}; }
    if(ch == 'm') { prefix_ = Prefix::Mark; return {};}
    if(ch == '`') { prefix_ = Prefix::MarkJump; return{};}
    if(ch == '"') { prefix_ = Prefix::Register; return {};}
    if(ch == 'r') { prefix_ = Prefix::Replace; return {};}
    if(ch == 'g') { prefix_ = Prefix::G; return {};}
    if(ch == 'q') { prefix_ = Prefix::Macro; return {};}
    if(ch == '@') { prefix_ = Prefix::MacroPlay; return {};}

    // 6) 操作符
    if(ch == 'd' || ch == 'c' || ch == 'y' || ch == '<' || ch == '>') {
        if(visual_active_) {
            ActionKind kind = (ch == 'd') ? ActionKind::Delete :
                              (ch == 'c') ? ActionKind::Change : 
                              (ch == 'y') ? ActionKind::Yank :
                              (ch == '<') ? ActionKind::Outdent : ActionKind::Indent; 
            size_t count = TakeCount();
            EditorAction a;
            a.kind_ = kind;
            a.reg_ = pending_reg_;
            a.count_ = count;
            ResetAll();
            return a;
        }
    }
    if(ch == 'd' || ch == 'c' || ch == 'y' || ch == '<' || ch == '>') {
        ActionKind op;
        switch(ch) {
            case 'd': op = ActionKind::Delete; break;
            case 'c': op = ActionKind::Change; break;
            case 'y': op = ActionKind::Yank; break;
            case '>': op = ActionKind::Indent; break;
            case '<': op = ActionKind::Outdent; break;
            default: break;
        }
        if(pending_op_.has_value()) {
            if(*pending_op_ == op) {
                // dd / cc / yy
                const bool has_second = (count_accum_ != 0);
                size_t c2 = TakeCount();
                EditorAction a;
                a.kind_ = *pending_op_;
                a.reg_ = pending_reg_;
                a.count_ = pending_count_ * c2;
                a.has_count_ = has_pending_count_ || has_second;
                a.linewise_ = true;
                ResetAll();
                return a;
            }
            ResetAll();
            return {};
        }
        pending_count_ = TakeCount();
        has_pending_count_ = has_explicit_count_;
        pending_op_ = op;
        return {};
    }
    // 7) 待定操作符
    if(pending_op_.has_value()) {
        auto m = TranslateMotion(ch);
        if(m.has_value()) {
            const bool had_motion_count = (count_accum_ != 0);
            size_t motion_count = TakeCount();
            size_t total = pending_count_ * motion_count;

            EditorAction a;
            a.kind_ = *pending_op_;
            a.motion_ = *m;
            a.reg_ = pending_reg_;
            a.count_ = total;
            a.has_count_ = has_pending_count_ || had_motion_count;
            a.linewise_ = MotionIsLinewise(*m);
            if(*m == Motion::MatchingBracket &&(has_pending_count_ || had_motion_count))
                a.linewise_ = true;
            ResetAll();
            return a;
        }
        ResetAll();
        return {};
    }
    // 8) 普通 motion
    if(auto m = TranslateMotion(ch); m.has_value()) {
        const bool has_count = (count_accum_ != 0);
        size_t c = TakeCount();
        EditorAction a = MakeMotion(*m, c);
        a.has_count_ = has_count;
        ResetAll();
        return a;
    }
    // 9) 普通 command
    return TranslateCommand(ch);
}

} // namespace sjtu
