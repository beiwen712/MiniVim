#include "Editor.hpp"
#include "tests.cpp"

#include <algorithm>
#include <cctype>
#include <exception>
#include <iostream>
#include <fstream>

//以下提示均可用于Basic部分的实现,部分函数在Advanced部分中需要修改
//在该文件中,有些函数我们完整保留了正确的实现,有些函数去掉了一些,其余的完全需要你自己填写
namespace sjtu {

//匿名namespace,提供了只给当前文件使用的辅助函数
namespace {
bool is_textobject(Motion m) {
    switch(m) {
        case Motion::InnerWord:
        case Motion::AWord:
        case Motion::InnerWORD:
        case Motion::AWORD:
        case Motion::InnerSentence:
        case Motion::ASentence:
        case Motion::InnerParagraph:
        case Motion::AParagraph:
        case Motion::InnerParen: 
        case Motion::AParen:
        case Motion::InnerBracket: 
        case Motion::ABracket:
        case Motion::InnerBrace:
        case Motion::ABrace:
        case Motion::InnerAngle:
        case Motion::AAngle:
        case Motion::InnerQuote:
        case Motion::AQuote:
            return true;
        default:
            return false;
    }
}

const size_t tabStop = 4;
inline size_t NextScreenColumn(size_t column, char value) {
    //返回从column开始显示value后的位置:Tab跳到下一个制表位,普通字符占1列
    if (value == '\t') {
        return column + (tabStop - (column % tabStop)); 
    }

    return column + 1;
}
std::string Trim(std::string value) {
    //去掉字符串两端的空白,保留中间的内容;全部是空白时返回空字符串
    //你可以分别从两端找到第一个非空白字符,注意反向迭代器转回正向迭代器时的边界
    auto not_space=[](char ch) {
        return !std::isspace(static_cast<unsigned char>(ch));
    };
    auto left = std::find_if(value.begin(), value.end(), not_space);
    if(left==value.end()) {
        return "";
    }
    auto right_rev = std::find_if(value.rbegin(), value.rend(), not_space);
    auto right = right_rev.base();
    return std::string(left, right);
    // throw std::runtime_error("Not implemented.");
}

//判断是否为ASCII可打印字符,Tab由插入模式另外处理
bool IsPrintable(char value) { return value >= 0x20U && value < 0x7FU; }
Position FindNext(const Buffer& b, Position start, const std::string& pattern, bool forward, bool include_current) {
    const size_t total = b.GetLineCount();
    if(pattern.empty() || total == 0) return start;

    Position cur = start;
    bool first = true;
    size_t visited = 0;
    while(visited <= total) {
        const auto& line = b.GetLineAt(cur.row_);
        if(forward) {
            size_t from = 0;
            if(first) {
                from = include_current ? cur.column_ : cur.column_ + 1;
            } else {
                from = 0;
            }
            if(from <= line.size()) {
                size_t pos = line.find(pattern, from);
                if(pos != std::string::npos) return {cur.row_, pos};
            }
        } else {
            size_t from = 0;
            bool do_search = true;
            if(first) {
                if(include_current) {
                    from = cur.column_;
                } else {
                    if(cur.column_ == 0) {
                        do_search = false;
                    } else {
                        from = cur.column_ - 1;
                    }
                }
            } else {
                from = line.empty() ? 0 : line.size() - 1;
            }
            if(do_search) {
                size_t pos = line.rfind(pattern, from);
                if(pos != std::string::npos) return {cur.row_, pos};
            }
        }
        if(forward) {
            cur = {(cur.row_ + 1) % total, 0};
        } else {
            if(cur.row_ == 0) {
                cur = {total - 1, b.GetLineAt(total - 1).size()};
            } else {
                cur = {cur.row_ - 1, b.GetLineAt(cur.row_ - 1).size()};
            }
        }
        first = false; ++visited;
    }
    return start;
}
std::vector<Position> FindAllMatches(const Buffer& b, const std::string& pattern) {
    std::vector<Position> matches;
    if(pattern.empty()) return matches;
    const std::size_t plen = pattern.size();
    for(std::size_t row = 0; row < b.GetLineCount(); ++row) {
        const auto& line = b.GetLineAt(row);
        if(line.size() < plen) continue;
        std::size_t col = 0;
        while(col + plen <= line.size()) {
            std::size_t pos = line.find(pattern, col);
            if(pos == std::string::npos) break;
            matches.push_back({row, pos});
            col = pos + 1;
        }
    }
    return matches;
}
std::optional<Position> FindNthMatch(const std::vector<Position>& matches, Position start, bool forward, std::size_t count) {
    if(matches.empty()) return std::nullopt;
    const std::size_t n = matches.size();
    if(count == 0) count = 1;
    if(forward) {
        std::size_t start_idx = n;
        for(std::size_t i = 0; i < n; ++i) {
            if(matches[i].row_ > start.row_ || (matches[i].row_ == start.row_ && matches[i].column_ > start.column_)) {
                start_idx = i;
                break;
            }
        }
        if(start_idx == n) start_idx = 0;
        return matches[(start_idx + count - 1) % n];
    } else {
        std::size_t start_idx = n;
        for(std::size_t i = n; i > 0; --i) {
            std::size_t idx = i - 1;
            if(matches[idx].row_ < start.row_ || (matches[idx].row_ == start.row_ &&matches[idx].column_ < start.column_)) {
                start_idx = idx;
                break;
            }
        }
        std::size_t base = (start_idx == n) ? (n - 1) : start_idx;
        std::size_t offset = (count - 1) % n;
        return matches[(base + n - offset) % n];
    }
}

} // namespace

//用path初始化文件缓冲区,Terminal构造时会准备好终端输入环境
Editor::Editor(const std::filesystem::path& path) : buffer_(path), terminal_() {}

void Editor::Run() {
    //每轮先刷新画面,再读取并处理一个按键;退出循环后清屏
    // RunAll();
    // return;
    terminal_.ClearScreen();
    while (running_) {
        RefreshScreen();
        ProcessKey(terminal_.ReadKey());
    }
    terminal_.ClearScreen();
}

//返回编辑器是否还需要继续运行
bool Editor::IsRunning() const noexcept { return false; }

void Editor::RefreshScreen() {
    //1. 获取终端大小(GetScreenSize),更新窗口可显示的范围,并让光标落在可见区域内
    auto terminal_size = terminal_.GetScreenSize();
    window_.Resize(terminal_size);
    window_.EnsureCursorVisible(buffer_);
    //2. 把当前模式、命令和提示打包成RenderState
    RenderState state;
    state.mode_ = mode_;
    state.command_ = command_;
    state.message_ = message_;
    state.search_prompt_ = search_mode_ ? (pending_forward_ ? '/' : '?') : ':';
    state.visual_active_ = visual_.active_;
    state.visual_line_mode_ = visual_.line_mode_;
    state.visual_start_ = visual_.start_;
    state.visual_end_ = window_.GetCursor();
    //3. 让Renderer生成一帧字符串,再交给Terminal输出
    terminal_.WriteOutput(renderer_.Render(buffer_, window_, state));
    //这里是你唯一需要调用Terminal中的接口的地方,请调用WriteOutput
    // throw std::runtime_error("Not implemented.");
}

void Editor::ProcessKey(KeyEvent key) {
    //1. (可选)先处理所有模式都能使用的Ctrl-Q,用于紧急退出
    if(key.IsControl('q')) {
        running_ = false;
        return;
    }

    if(recording_ && playback_depth_ == 0 && mode_ == Mode::Normal && key.code_ == KeyCode::Character && key.value_ == 'q' && !normal_parser_.AwaitsOperand()) {
        StopRecording();
        return;
    }
    if(recording_ && playback_depth_ == 0) {
        RecordKey(key);
    }
    //2. 按当前模式分发给命令行或插入模式的处理函数
    switch(mode_) {
        case Mode::Insert:
            HandleInsert(key);
            return;
        case Mode::CommandLine:
            HandleCommandLine(key);
            return;
        case Mode::Visual:
            HandleVisual(key);
            return;
        case Mode::Normal:
        default:
            break;
    }
    //3. Normal模式下清除旧提示,将按键交给parser,再执行生成的Action
    message_.clear();
    EditorAction action = normal_parser_.Feed(key);
    Execute(action);
    // throw std::runtime_error("Not implemented.");
}

void Editor::Execute(const EditorAction& action) {
    //根据Action的种类调用对应模块
    switch (action.kind_) {
    case ActionKind::None:
        return;
    case ActionKind::Move:
        if(!action.motion_.has_value()) return;
        if(*action.motion_ == Motion::Mark) {
            auto pos = window_.GetMark(action.ch_);
            if(pos.has_value() && pos->row_ < buffer_.GetLineCount()) {
                window_.SetCursor(buffer_, *pos, false);
            }
            return;
        }

        if(visual_.active_ && is_textobject(*action.motion_)) {
            auto tr = window_.GetTextObjectRange(buffer_, *action.motion_, action.count_, action.ch_);
            if(tr.start_.row_ != tr.end_.row_ || tr.start_.column_ != tr.end_.column_) {
                visual_.start_ = tr.start_;
                Position last = tr.end_;
                if(last.column_ > 0) --last.column_;
                window_.SetCursor(buffer_, last, false);
            } 
            return;
        }
        window_.ApplyMotion(buffer_, *action.motion_, action.count_, action.has_count_);
        return;//交给Window吧
    case ActionKind::InsertBefore:
        // throw std::runtime_error("???");
        BeginInsertRecord(action);
        BeginEdit(window_.GetCursor());
        EnterInsert(window_.GetCursor(), action.count_);
        //进入InsertMode,Editor自己就有对应方法
        return;
    case ActionKind::InsertAfter: {
        Position p = window_.GetCursor();
        const std::string& line=buffer_.GetLineAt(p.row_);
        if(!line.empty()) {
            p.column_ += 1;
        }
        BeginInsertRecord(action);
        BeginEdit(p);
        EnterInsert(p, action.count_);
        //从当前Char之后进入InsertMode
        //特判:如果Buffer表示当前Cursor所在的行是空的怎么办?
        return;
    } //还没弄
    case ActionKind::EnterCommandLine:
        //进入Command Mode
        mode_ = Mode::CommandLine;
        message_.clear();
        command_.clear();
        search_mode_ = false;
        //记得清空当前的message之类的遗留状态
        return;
    case ActionKind::Delete:
    case ActionKind::Change:
    case ActionKind::Yank:
        if(visual_.active_) {
            ExecuteVisualOperator(action);
            return;
        }
        ExecuteOperator(action);
        return;
    case ActionKind::DeleteChar:
        ExecuteDeleteChar(action, false); break;
    case ActionKind::DeleteCharBackward:
        ExecuteDeleteChar(action, true); break;
    case ActionKind::Put:
        ExecutePut(action); break;
    case ActionKind::JoinLines:
        ExecuteJoinLines(action); break;
    case ActionKind::ToggleCase:
        if(visual_.active_) {
            Position start = visual_.start_;
            Position end = window_.GetCursor();
            Position lo = start, hi = end;
            if(lo.row_ > hi.row_ || (lo.row_ == hi.row_ && lo.column_ > hi.column_))
                std::swap(lo, hi);
            ++hi.column_;
            if(hi.column_ > buffer_.GetLineAt(hi.row_).size()) {
                if(hi.row_ + 1 < buffer_.GetLineCount()) {
                    ++hi.row_;
                    hi.column_ = 0;
                } else {
                    hi.column_ = buffer_.GetLineAt(hi.row_).size();
                }
            }
            auto toggle_char = [](char& ch) {
                unsigned char uc = static_cast<unsigned char>(ch);
                if(std::islower(uc)) ch = static_cast<char>(std::toupper(uc));
                else if(std::isupper(uc)) ch = static_cast<char>(std::tolower(uc));
            };
            BeginEdit(lo);
            if(lo.row_ == hi.row_) {
                std::string line = buffer_.GetLineAt(lo.row_);
                for(std::size_t c = lo.column_; c < hi.column_; ++c)
                    toggle_char(line[c]);
                buffer_.SetLine(lo.row_, line);
            } else {
                std::string first = buffer_.GetLineAt(lo.row_);
                for(std::size_t c = lo.column_; c < first.size(); ++c)  
                    toggle_char(first[c]);
                buffer_.SetLine(lo.row_, first);
                for(std::size_t r = lo.row_ + 1; r < hi.row_; ++r) {
                    std::string mid = buffer_.GetLineAt(r);
                    for(char&ch : mid) toggle_char(ch);
                    buffer_.SetLine(r, mid);
                }
                std::string last = buffer_.GetLineAt(hi.row_);
                for(std::size_t c = 0; c < hi.column_; ++c)
                    toggle_char(last[c]);
                buffer_.SetLine(hi.row_, last);
            }
            window_.SetCursor(buffer_, lo, false);
            ExitVisual();
            if(CommitEdit()) RecordVisualRepeat(action, hi, lo);
            return;
        } else ExecuteToggleCase(action); break;
    case ActionKind::InsertLineBelow:
        ExecuteInsertLine(action, false); break;
    case ActionKind::InsertLineAbove:
        ExecuteInsertLine(action, true); break;
    case ActionKind::InsertAtLineStart:
        ExecuteInsertAtLine(action, false); break;
    case ActionKind::InsertAtLineEnd:
        ExecuteInsertAtLine(action, true); break;
        
    case ActionKind::SearchForward:
    case ActionKind::SearchBackward:
        mode_ = Mode::CommandLine;
        command_.clear();
        message_.clear();
        search_mode_ = true;
        search_input_.clear();
        pending_forward_ = (action.kind_ == ActionKind::SearchForward);
        // search_.forward_ = (action.kind_ == ActionKind::SearchForward);
        search_count_ = action.count_;
        search_has_count = action.has_count_;
        break;
    case ActionKind::SearchNext:
        if(search_.valid_ && !search_.pattern_.empty())
            SearchJump(action.count_, search_.forward_);
        break;
    case ActionKind::SearchPrev:
        if(search_.valid_ && !search_.pattern_.empty())
            SearchJump(action.count_, !search_.forward_);
        break;
    case ActionKind::SetMark:
        window_.SetMark(action.ch_);
        return;
    case ActionKind::ReplaceChar:
        ExecuteReplaceChar(action);
        return;
    case ActionKind::Indent:
    case ActionKind::Outdent:
        if(visual_.active_) ExecuteVisualIndent(action, action.kind_ == ActionKind::Indent);
        else ExecuteIndent(action, action.kind_ == ActionKind::Indent);
        return;
    case ActionKind::StartRecord:
        recording_ = true;
        recording_reg_ = action.ch_;
        recording_keys_.clear();
        return;
    case ActionKind::ReplayMacro:
        ReplayMacro(action.ch_, action.count_);
        return;
    case ActionKind::ReplayLastMacro:
        ReplayLastMacro(action.count_);
        return;
    case ActionKind::Undo:
        ExecuteUndo(action.count_);
        return;
    case ActionKind::Redo:
        ExecuteRedo(action.count_);
        return;
    case ActionKind::UndoLine:
        ExecuteUndoLine();
        return;
    case ActionKind::EnterVisual:
        EnterVisual(false, action.count_);
        return;
    case ActionKind::EnterVisualLine:
        EnterVisual(true, action.count_);
        return;
    case ActionKind::SwapVisual:
        if(visual_.active_) {
            Position tmp = window_.GetCursor();
            window_.SetCursor(buffer_, visual_.start_, false);
            visual_.start_ = tmp;
        }
        return;
    case ActionKind::ScrollTop:
        window_.ScrollToTop(buffer_);
        return;
    case ActionKind::ScrollCenter:
        window_.ScrollToCenter(buffer_);
        return;
    case ActionKind::ScrollBottom:
        window_.ScrollToBottom(buffer_);
        return;
    case ActionKind::ScrollDown: {
        size_t c = action.count_;
        if(c > buffer_.GetLineCount()) c = buffer_.GetLineCount();
        window_.ScrollByLines(buffer_, 1ll * static_cast<long long>(c));
        return;
    }
        
    case ActionKind::ScrollUp: {
        size_t c = action.count_;
        if(c > buffer_.GetLineCount()) c = buffer_.GetLineCount();
        window_.ScrollByLines(buffer_, -1ll * static_cast<long long>(c));
        return;
    }
        
    case ActionKind::ScrollHalfDown:
        window_.ScrollHalfScreen(buffer_, true, action.count_, action.has_count_);
        return;
    case ActionKind::ScrollHalfUp:
        window_.ScrollHalfScreen(buffer_, false, action.count_, action.has_count_);
        return;
    case ActionKind::Repeat:
        ExecuteRepeat(action.count_, action.has_count_);
        return;
    default:
        break;
    }
}

//Insert模式下Editor对于KeyEvent的处理.
void Editor::HandleInsert(KeyEvent key) {
    //在该函数中你需要同时照顾Buffer和Window的状态
    //1. 若是Escape退出插入模式
    if(pending_insert_active_) {
        switch(key.code_) {
            case KeyCode::Character:
                if(key.value_ == '\t') pending_insert_text_ += '\t';
                else if(IsPrintable(key.value_)) pending_insert_text_ += key.value_;
                break;
            case KeyCode::Enter: 
                pending_insert_text_ += '\n'; 
                break;
            case KeyCode::Backspace:
                pending_insert_text_ += '\x7f';
                break;
            case KeyCode::Delete:
                pending_insert_text_ += "\x1b[3~";
                break;
            default:
                break;
        }
    }
    if(key.code_ == KeyCode::Escape) {
        LeaveInsert();
        return ;
    }
    //2. Enter在光标处分行,光标移动到新行开头
    Position p = window_.GetCursor();
    if(key.code_ == KeyCode::Enter) {
        SplitLineAt(p.row_, p.column_);
        window_.SetCursor(buffer_, Position{p.row_ + 1, 0}, true);
        return ;
    }
    //3. Backspace删除前一个字符;若在行首且不是第一行,则与上一行合并
    if(key.code_ == KeyCode::Backspace) {
        if(p.column_ > 0) {
            buffer_.EraseCharacter(p.row_, p.column_ - 1);
            window_.SetCursor(buffer_, Position{p.row_, p.column_ - 1}, true);
        } else if(p.row_ > 0) {
            std::size_t prev_len = buffer_.GetLineAt(p.row_ - 1).size();
            const std::size_t row_len = buffer_.GetLineAt(p.row_ - 1).size();
            const bool next_empty = buffer_.GetLineAt(p.row_).empty();
            buffer_.JoinLine(p.row_ - 1); // p.row_  ->  p.row_ -1;
            window_.NotifyLineJoined(p.row_ - 1, row_len, false, next_empty);
            window_.SetCursor(buffer_, Position{p.row_ - 1, prev_len}, true);
        }
    }
    // Add:Del分支
    if(key.code_ == KeyCode::Delete) {
        Position p = window_.GetCursor();
        const auto& line = buffer_.GetLineAt(p.row_);
        if(p.column_ < line.size()) {
            buffer_.EraseCharacter(p.row_, p.column_);
            window_.SetCursor(buffer_, p, true);
        } else if(p.row_ + 1 < buffer_.GetLineCount()) {
            const std::size_t row_len = line.size();
            const bool next_empty = buffer_.GetLineAt(p.row_ + 1).empty();
            buffer_.JoinLine(p.row_);
            window_.NotifyLineJoined(p.row_, row_len, false, next_empty);
            window_.SetCursor(buffer_, p, true);
        }
        return;
    }
    //4. 可打印字符和Tab插入当前位置,光标向后移动一列
    if(key.code_ == KeyCode::Character) {
        if(key.value_ == '\t') {
            buffer_.InsertCharacter(p.row_, p.column_, '\t');
            window_.SetCursor(buffer_, Position{p.row_, p.column_ + 1}, true);
        } else if(IsPrintable(key.value_)) {
            buffer_.InsertCharacter(p.row_, p.column_, key.value_);
            window_.SetCursor(buffer_, Position{p.row_, p.column_ + 1}, true);
        }
        return ;
    }
    //修改内容后记得同步Window中的光标,插入模式允许光标位于line.size()
    // throw std::runtime_error("Not implemented.");
}
void Editor::EnterInsert(Position position, size_t count, InsertState::Kind kind) {
    //切换到Insert模式,设置插入位置并清除旧提示;允许光标停在行尾字符之后
    
    insert_state_.active_ = true;
    insert_state_.start_ = position;
    insert_state_.count_ = (count == 0) ? 1 : count;
    insert_state_.kind_ = kind;

    mode_ = Mode::Insert;
    message_.clear();
    window_.SetCursor(buffer_, position, true);
    line_snapshot_ = LineSnapshot{ position.row_, buffer_.GetLineAt(position.row_), position.column_ };
    // throw std::runtime_error("???");
    // throw std::runtime_error("Not implemented.");
}

void Editor::LeaveInsert() {
    //从插入位置回到Normal模式的字符位置:不在行首时先左移一列,再限制光标范围
    if(insert_state_.active_ && insert_state_.count_ > 1) {
        ReplayInsert();
    }
    insert_state_.active_ = false;
    insert_state_.count_ = 1;
    insert_state_.kind_ = InsertState::Kind::Normal;

    mode_ = Mode::Normal;
    Position p = window_.GetCursor();
    if(p.column_ > 0 ) p.column_ -= 1;
    window_.SetCursor(buffer_, p, false);
    if(CommitEdit()) FinishInsertRecord();
    // throw std::runtime_error("Not implemented.");
}

void Editor::ReplayInsert() {
    if(insert_state_.count_ <= 1) return;
    if(insert_state_.kind_ == InsertState::Kind::LineBelow) {
        size_t start_row = insert_state_.start_.row_;
        const std::string content = buffer_.GetLineAt(start_row);
        for(size_t i = 1; i < insert_state_.count_; ++i) {
            InsertLineAt(start_row + i, content);
        }
        window_.SetCursor(buffer_,
            {start_row + insert_state_.count_ - 1, 
            content.empty() ? 0 : content.size() - 1}, false);
    } else if(insert_state_.kind_ == InsertState::Kind::LineAbove) {
        size_t start_row = insert_state_.start_.row_;
        const std::string content = buffer_.GetLineAt(start_row);
        for(size_t i = 1; i < insert_state_.count_; ++i) {
            InsertLineAt(start_row, content);
        }
        window_.SetCursor(buffer_,
            {start_row + insert_state_.count_ - 1, 
            content.empty() ? 0 : content.size() - 1}, false);
    } else {
        Position cur = window_.GetCursor();
        std::string text = buffer_.GetRange(
            insert_state_.start_.row_, insert_state_.start_.column_,
            cur.row_, cur.column_
        );
        for(size_t i = 1; i < insert_state_.count_; ++i) {
            size_t row = cur.row_;
            size_t col = cur.column_;
            for(char c : text) {
                if(c == '\n') {
                    SplitLineAt(row, col);
                    ++row; col = 0;
                } else {
                    buffer_.InsertCharacter(row, col, c);
                    ++col;
                }
            }
            cur = {row, col};
        }
        window_.SetCursor(buffer_, cur, true);
    }
}


void Editor::HandleCommandLine(KeyEvent key) {
    //命令内容保存在command_中,不修改Buffer
    if(key.code_ == KeyCode::Escape) {
        LeaveCommandLine();
        search_mode_ = false;
        search_has_count = false;
        search_count_ = 1;
        return ;
    }
    //Escape取消命令,Enter执行命令,Backspace/Delete删除末尾字符,可打印字符追加到末尾
    if(key.code_ == KeyCode::Enter) {
        if(search_mode_) {
            ExecuteSearch();
            LeaveCommandLine();
            search_mode_ = false;
        } else {
            ExecuteCommandLine();
        }
        return ;
    }
    //注意空命令不能再删除字符
    if(key.code_ == KeyCode::Backspace || key.code_ == KeyCode::Delete) {
        if(!command_.empty()) {
            command_.pop_back();
        }
        return ;
    }
    if(key.code_ == KeyCode::Character && IsPrintable(key.value_)) {
        command_.push_back(key.value_);
    }
    // throw std::runtime_error("Not implemented.");
}

void Editor::ExecuteCommandLine() {
    //1. 保存去掉首尾空白后的命令(用trim),再退出命令行模式,因为退出会清空command_
    std::string cmd = Trim(command_);
    LeaveCommandLine();
    //2. 空命令直接返回,否则按第一个空格或Tab拆成命令名和参数
    if(cmd.empty()) return;
    std::string name = cmd;
    std::string arg;
    auto sep = cmd.find_first_of(" \t");
    if(sep != std::string::npos) {
        name = cmd.substr(0, sep);
        arg = Trim(cmd.substr(sep + 1));
    }
    // ! 后缀处理
    bool force = false;
    if(!name.empty() && name.back() == '!') {
        force = true;
        name.pop_back();
    }

    if(name.empty()) {
        message_ = "Not an editor command";
        return;
    }

    if(name == "wq") {
        if(arg.empty()) {
            if(!SaveBuffer({})) return;
        } else {
            //
            if(!SaveBuffer(arg)) return;
        }
        running_ = false;
        return;
    }
    // write
    if(IsPrefixOf(name, "write")) {
        if(arg.empty()) {
            if(!SaveBuffer({})) return;
        } else {
            WriteFileKeepName(arg);
        }
        return;
    }
    // quit
    if(IsPrefixOf(name, "quit")) {
        if(!force && buffer_.IsModified()) {
            message_ = "E37: No write since last change (add ! to override)";
            return;
        }
        running_ = false;
        return;
    }
    //edit
    if(IsPrefixOf(name, "edit")) {
        if(!arg.empty() && arg.find_first_of(" \t") != std::string::npos) {
            message_ = "E488: Trailing characters";
            return;
        }
        if(!force && buffer_.IsModified()) {
            message_ = "E37: No write since last change (add ! to override)";
            return;
        }
        if(arg.empty()) {
            if(buffer_.GetPath().empty()) {
                message_ = "E32: No file name";
                return;
            }
            ReloadBuffer(buffer_.GetPath());
        } else {
            ReloadBuffer(arg);
        }
        return;
    }
    message_ = "Not an editor command: " + name;    
}

void Editor::LeaveCommandLine() {
    //恢复Normal模式并清空正在输入的命令
    mode_ = Mode::Normal;
    command_.clear();
    search_mode_ = false;
    // throw std::runtime_error("Not implemented.");
}


bool Editor::SaveBuffer(const std::filesystem::path& path) {
    //1. path为空时调用Save,否则调用SaveAs
    try{
        if(path.empty()) {
            buffer_.Save();
        } else {
            buffer_.SaveAs(path);
        }
        //2.捕获保存时的异常,把错误写入message_并返回false
    } catch(const std::exception& e) {
        message_ = e.what();
        return false;
    }
    //3. 成功后生成包含文件名和行数的提示,返回true,供wq判断是否可以退出
    message_ = "\"" + buffer_.GetDisplayName() + "\" "
             + std::to_string(buffer_.GetLineCount()) + "L written";
    return true;
    // throw std::runtime_error("Not implemented.");
}

void Editor::ExecuteOperator(const EditorAction& action) {
    const Position start = window_.GetCursor();
    EditorAction effective_action = action; // cw -> ce
    if(effective_action.motion_.has_value() &&
        *effective_action.motion_ == Motion::LineEnd &&
        effective_action.count_ > 1 &&
        start.row_ + 1 >= buffer_.GetLineCount()) {
        return;
    }
    if(!effective_action.linewise_ &&
        effective_action.kind_ == ActionKind::Change &&
        effective_action.motion_.has_value()) {
        const auto& line = buffer_.GetLineAt(start.row_);
        const bool on_blank = start.column_ >= line.size() || line[start.column_] == ' ' || line[start.column_] == '\t';
        if(!on_blank) {
            if(*effective_action.motion_ == Motion::WordForward) {
                effective_action.motion_ = Motion::WordEnd;
            } else if(*effective_action.motion_ == Motion::BigWordForward) {
                effective_action.motion_ = Motion::BigWordEnd;
            }
        }
    }
    if(effective_action.linewise_) {
        size_t r1 = start.row_;
        size_t r2 = start.row_;
        Position motion_end = start;
        bool has_motion = effective_action.motion_.has_value();
        if(has_motion) {
            motion_end = ComputeMotionEnd(effective_action);
            bool is_vertical = (*effective_action.motion_ == Motion::Up ||
                                *effective_action.motion_ == Motion::Down);
            if(is_vertical && motion_end.row_ == start.row_) return;
            r1 = std::min(start.row_, motion_end.row_);
            r2 = std::max(start.row_, motion_end.row_);
        } else if(effective_action.count_ > 1) {
            r2 = std::min(r1 + effective_action.count_ - 1, buffer_.GetLineCount() - 1);
        }

        std::string text = buffer_.GetLines(r1, r2);
       
        WriteRegister(effective_action.reg_, text, true);

        if(effective_action.kind_ == ActionKind::Yank) {
            if(has_motion && motion_end.row_ < start.row_) {
                window_.SetCursor(buffer_, motion_end, false);
            } else {
                window_.SetCursor(buffer_, start, false);
            }
            return;
        }

        if(effective_action.kind_ == ActionKind::Change) {
            BeginInsertRecord(effective_action);
            BeginEdit({r1, 0});
            for(size_t r = r2; r > r1; --r) 
                EraseLineAt(r);
            buffer_.SetLine(r1, "");
            window_.SetCursor(buffer_, {r1, 0}, true);
            EnterInsert({r1, 0});
            return;
        }

        if(effective_action.kind_ == ActionKind::Delete) {
            Position restore = {r1, r1 == start.row_ ? start.column_ : 0};
            BeginEdit(restore);
            for(size_t r = r2 + 1; r-- > r1; ) 
                EraseLineAt(r);
            size_t now_row = std::min(r1, buffer_.GetLineCount() - 1);
            const auto& nl = buffer_.GetLineAt(now_row);
            std::size_t col = 0;
            while(col < nl.size() && (nl[col] == ' ' || nl[col] == '\t')) ++col;
            if(col >= nl.size()) col = nl.empty() ? 0 : nl.empty() - 1;
            window_.SetCursor(buffer_, {now_row, col}, false);
            if(CommitEdit()) RecordRepeat(action);
            return;
        }

        return;
    }
    // ----- 2) charwise: dw / de / d$ / cw / yw ... -----
    Position lo = start, hi = start;
    bool reserved = false;

    if(effective_action.motion_.has_value() && is_textobject(*effective_action.motion_)) {
        Window::TextRange tr = window_.GetTextObjectRange(buffer_, *effective_action.motion_, effective_action.count_, effective_action.ch_);
        if(tr.start_.row_ == tr.end_.row_ && tr.start_.column_ == tr.end_.column_) return;
        lo = tr.start_;
        hi = tr.end_;
    } else {
        Position end = ComputeMotionEnd(effective_action);
        hi = end;
        reserved = (end.row_ < start.row_) || (end.row_ == start.row_ && end.column_ < start.column_);
        if(reserved) std::swap(lo, hi);

        if(MotionIsInclusive(*effective_action.motion_)) {
            const auto& line = buffer_.GetLineAt(hi.row_);
            if(hi.column_ < line.size()) 
                ++hi.column_;
            else if(!line.empty() && hi.row_ + 1 < buffer_.GetLineCount()) {
                ++hi.row_; hi.column_ = 0;
            }
        } else {
            const auto& line = buffer_.GetLineAt(hi.row_);
            const bool non_empty_range = !(lo.row_ == hi.row_ && lo.column_ == hi.column_);
            const bool is_forward_word = 
                *effective_action.motion_ == Motion::WordForward ||
                *effective_action.motion_ == Motion::BigWordForward;
            

            const bool is_right = *effective_action.motion_ == Motion::Right;
            if(hi.row_ == buffer_.GetLineCount() - 1 && !line.empty()) {
                if(non_empty_range && hi.column_ == line.size() - 1 && !is_right) {
                    hi.column_ = line.size();
                } else if(hi.column_ == line.size() - 1 && is_forward_word) {
                    hi.column_ = line.size();
                }
            }   
            const bool clamped_at_end = is_right && hi.column_ == line.size() - 1 && lo.column_ + effective_action.count_ > line.size() - 1;
            if(clamped_at_end) hi.column_ = line.size();
        }
    }


    if(effective_action.kind_ == ActionKind::Delete && lo.row_ != hi.row_) {
        const auto& sl = buffer_.GetLineAt(lo.row_);
        const auto& el = buffer_.GetLineAt(hi.row_);
        bool only_blank_before = true;
        for(std::size_t c = 0; c < lo.column_; ++c) {
            if(sl[c] != ' ' && sl[c] != '\t') {only_blank_before = false; break;}
        }
        bool only_blank_after = true;
        for(std::size_t c = hi.column_; c < el.size(); ++c) {
            if(el[c] != ' ' && el[c] != '\t') {only_blank_after = false; break;}
        }
        if(only_blank_before && only_blank_after) {
            std::string text = buffer_.GetLines(lo.row_, hi.row_);
            // if(!text.empty()) 
            WriteRegister(effective_action.reg_, text, true);
            for(std::size_t r = hi.row_ + 1; r-- > lo.row_; ) EraseLineAt(r);
            std::size_t nr = std::min(lo.row_, buffer_.GetLineCount() - 1);
            const auto& nl = buffer_.GetLineAt(nr);
            std::size_t col = 0;
            while(col < nl.size() && (nl[col] == ' ' || nl[col] == '\t')) ++col;
            if(col >= nl.size()) col = 0;
            window_.SetCursor(buffer_, {nr, col}, false);
            return; 
        }
    }

    std::string text = buffer_.GetRange(lo.row_, lo.column_, hi.row_, hi.column_);

    if(!text.empty()) WriteRegister(effective_action.reg_, text, false);

    if(effective_action.kind_ == ActionKind::Yank) {
        if(reserved) window_.SetCursor(buffer_, lo, false);
        return;
    }

    if(lo.row_ != hi.row_) {
        window_.NotifyLinesDeleted(lo.row_ + 1, hi.row_ - lo.row_);
    }
    BeginEdit(lo);
    buffer_.EraseRange(lo.row_, lo.column_, hi.row_, hi.column_);
    if(effective_action.kind_ == ActionKind::Change) {
        window_.SetCursor(buffer_, lo, false);
        BeginInsertRecord(effective_action);
        EnterInsert(lo); 
    } else {
        bool is_dollar = effective_action.motion_.has_value() &&
                        *effective_action.motion_ == Motion::LineEnd;
        if(is_dollar && lo.column_ > 0) {
            window_.SetCursor(buffer_, {lo.row_, lo.column_ - 1}, false);
        } else {
            window_.SetCursor(buffer_, lo, false);
        }
        if(CommitEdit()) RecordRepeat(action);
    }
}

Position Editor::ComputeMotionEnd(const EditorAction& action) const {
    if(*action.motion_ == Motion::Mark) {
        auto pos = window_.GetMark(action.ch_);
        if(pos.has_value() && pos->row_ < buffer_.GetLineCount()) {
            return *pos;
        }
        return window_.GetCursor();
    }
    Window probe = window_;
    probe.ApplyMotion(buffer_, *action.motion_, action.count_, action.has_count_);
    return probe.GetCursor();
}

bool Editor::MotionIsInclusive(Motion m) const {
    switch(m) {
        case Motion::WordEnd:
        case Motion::BigWordEnd:
        case Motion::LineEnd:
        case Motion::MatchingBracket:
            return true;
        default:
            return false;
    }
}

void Editor::WriteRegister(char reg, std::string content, bool linewise) {
    char key = (reg == 0) ? '"' : reg;
    registers_[key] = Register{std::move(content), linewise}; 
    if(key != '"') registers_['"'] = registers_[key];
}

void Editor::ExecutePut(const EditorAction& action) {
    size_t count = action.count_ > 0 ? action.count_ : 1;
    char key = action.reg_ == 0 ? '"' : action.reg_;
    auto it = registers_.find(key);
    // std::cerr << it -> second.content_; system("pause");

    if(it == registers_.end()) return;
    if(!it->second.linewise_ && it->second.content_.empty()) return;
    const Register r = it -> second;
    Position p = window_.GetCursor();
    BeginEdit(p);
    // 行插入
    if(r.linewise_) {
        std::vector<std::string> lines;
        std::string cur;
        for(char c : r.content_) {
            if(c == '\n') { lines.push_back(cur); cur.clear(); }
            else cur += c;
        }
        lines.push_back(cur);
        size_t insert_row = (action.ch_ == 'p') ? p.row_ + 1 : p.row_;
        size_t total_rows = lines.size() * count;
        for(size_t i = 0; i < total_rows; ++i) {
            InsertLineAt(insert_row + i, lines[i % lines.size()]);
        }

        const auto& first = lines.front();
        size_t first_non_blank = 0;
        while(first_non_blank < first.size()
            && (first[first_non_blank] == ' ' || first[first_non_blank] == '\t'))
            ++first_non_blank;
        if(first_non_blank >= first.size()) 
            first_non_blank = first.empty() ? 0 : first.size() - 1;
        window_.SetCursor(buffer_, {insert_row, first_non_blank}, false);
        
        if(CommitEdit()) RecordRepeat(action);
        return;
    }
    // 逐字符插入
    size_t row = p.row_;
    size_t col = p.column_;
    std::string text = r.content_;
    // if(buffer_.GetLineCount() == 1 && buffer_.GetLineAt(0).empty()) {
        // text = (action.ch_ == 'p') ? ("\n" + text) : (text + "\n");
    // }

    if(action.ch_ == 'p' && !buffer_.GetLineAt(row).empty()) ++col;
    for(size_t co = 0; co < count; ++co) {
        for(char c : text) {
            if(c == '\n') {
                SplitLineAt(row, col);
                ++row;
                col = 0;
            } else {
                buffer_.InsertCharacter(row, col, c);
                ++col;
            }
        }
    }
    
    // 光标落回插入的最后一个字符
    if(col > 0) {
        window_.SetCursor(buffer_, {row, col - 1}, false);
    } else {
        window_.SetCursor(buffer_, {row, 0}, false);
    }
    if(CommitEdit()) RecordRepeat(action);
    //这里貌似有点问题？
}

void Editor::ExecuteDeleteChar(const EditorAction& action, bool backward) {
    size_t count = action.count_;
    size_t row = window_.GetCursor().row_;
    size_t col = window_.GetCursor().column_;
    std::string removed;
    if(backward) {
        if(col == 0) {
            // WriteRegister(action.reg_, "", false);
            window_.SetCursor(buffer_, {row, col}, false);
            return;
        }
        size_t actual = std::min(count, col);
        BeginEdit({row, col - actual});
        for(size_t i = 0; i < actual; ++i) {
            removed = buffer_.GetLineAt(row)[col - 1 - i] + removed;
            buffer_.EraseCharacter(row, col - 1 - i);
        }
        col -= actual;
    } else {
        size_t line_size = buffer_.GetLineAt(row).size();
        if(col >= line_size) {
            // WriteRegister(action.reg_, "", false);
            window_.SetCursor(buffer_, {row, col}, false);
            return;
        }
        size_t actual = std::min(count, line_size - col);
        BeginEdit({row, col});
        for(size_t i = 0; i < actual; ++i) {
            removed += buffer_.GetLineAt(row)[col];
            buffer_.EraseCharacter(row, col);
        }
        size_t new_size = buffer_.GetLineAt(row).size();
        if(col >= new_size) 
            col = new_size ? new_size - 1 : 0;
    }

    WriteRegister(action.reg_, removed, false);
    window_.SetCursor(buffer_, {row, col}, false);
    if(CommitEdit()) RecordRepeat(action);
}

void Editor::ExecuteJoinLines(const EditorAction& action) {
    Position p = window_.GetCursor();
    size_t count = action.count_;
    size_t times = std::max<size_t>(2, count) - 1;
    size_t cursor_col = 0;
    bool did_join = false;

    for(size_t i = 0; i < times; ++i) {
        size_t row = window_.GetCursor().row_;
        if(row + 1 >= buffer_.GetLineCount()) break;
        if(!did_join) BeginEdit(p);
        did_join = true;
        const bool next_empty = buffer_.GetLineAt(row + 1).empty();
        const std::string& a = buffer_.GetLineAt(row);
        const std::string& b_orig = buffer_.GetLineAt(row + 1);
        size_t b_start = 0;
        while(b_start < b_orig.size() && 
            (b_orig[b_start] == ' ' || b_orig[b_start] == '\t')) ++b_start;
        const std::string& b = b_orig.substr(b_start);

        const std::size_t row_len = a.size();
        std::string merged = a;
        bool added_space = false;
        if(!a.empty() && !b.empty()
            && a.back() != ' ' && a.back() != '\t'
            && b.front() != ')') {
            merged += ' ';
            added_space = true;
        }
        cursor_col = a.size();
        merged += b;
        if(line_snapshot_) {
            if(line_snapshot_->row_ == row + 1) line_snapshot_.reset();
            else if(line_snapshot_->row_ > row + 1) line_snapshot_->row_ -= 1;
        }
        buffer_.SetLine(row, merged);  
        window_.NotifyLineJoined(row, row_len, added_space, next_empty);
        buffer_.EraseLine(row + 1);
    }
    if(!did_join) return;
    size_t row = window_.GetCursor().row_;

    // J
    if(row < buffer_.GetLineCount()) {
        const auto& line = buffer_.GetLineAt(row);
        size_t col = cursor_col;
        if(line.empty()) {
            col = 0;
        } else if(col >= line.size()) {
            col = line.size() - 1;
        }
        window_.SetCursor(buffer_, {row, col}, false);
    }
    if(CommitEdit()) RecordRepeat(action);
}

void Editor::ExecuteToggleCase(const EditorAction& action) {
    Position p = window_.GetCursor();
    BeginEdit(p);
    size_t row = window_.GetCursor().row_;
    size_t col = window_.GetCursor().column_;
    size_t n = action.count_;
    std::string line = buffer_.GetLineAt(row);
    for(size_t i = 0; i < n && col + i < line.size(); ++i) {
        char& c = line[col + i];
        if(std::islower(static_cast<unsigned char>(c)))
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        else if(std::isupper(static_cast<unsigned char>(c)))
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    buffer_.SetLine(row, line);

    //光标右移 n 格，夹到最后一个
    size_t target = col + n;
    if(!line.empty() && target >= line.size()) target = line.size() - 1;
    window_.SetCursor(buffer_, {row, target}, false);
    if(CommitEdit()) RecordRepeat(action);
}

void Editor::ExecuteInsertLine(const EditorAction& action, bool above) {
    BeginInsertRecord(action);
    Position orig = window_.GetCursor();
    size_t row = window_.GetCursor().row_;
    size_t count = action.count_ > 0 ? action.count_ : 1;
    size_t insert_row = above ? row : row + 1;
/*    for(size_t i = 0; i < count; ++i) {
        buffer_.InsertLine(insert_row + i, "");
    }*/
    BeginEdit(orig);
    InsertLineAt(insert_row, "");
    EnterInsert({insert_row, 0}, count, above ? InsertState::Kind::LineAbove : InsertState::Kind::LineBelow);
}

void Editor::ExecuteInsertAtLine(const EditorAction& action, bool at_end) {
    BeginInsertRecord(action);
    size_t row = window_.GetCursor().row_;
    const auto& line = buffer_.GetLineAt(row);
    size_t count = action.count_ > 0 ? action.count_ : 1;
    if(at_end) {
        // A
        BeginEdit({row, line.size()});
        EnterInsert({row, line.size()}, count);
    } else {
        // I : 第一个非空白
        size_t col = 0;
        while(col < line.size() && (line[col] == ' ' || line[col] == '\t')) ++col;
        BeginEdit({row, col});
        EnterInsert({row, col}, count); 
    }
}

void Editor::ExecuteSearch() {
    if(command_.empty()) {
        if(!search_.valid_) return;
    } else {
        search_.pattern_ = command_;
        search_.valid_ = true;
    }
    size_t count = search_has_count ? search_count_ : 1;
    search_.forward_ = pending_forward_;
    SearchJump(count, search_.forward_);
    search_has_count = false;
    search_count_ = 1;
}

void Editor::SearchJump(size_t count, bool forward) {
    if(!search_.valid_ || search_.pattern_.empty()) return;
    if(count == 0) count = 1;
    auto matches = FindAllMatches(buffer_, search_.pattern_);
    auto pos = FindNthMatch(matches, window_.GetCursor(), forward, count);
    if(pos.has_value()) {
        window_.SetCursor(buffer_, *pos, false);
    } else {
        message_ = "Pattern not found: " + search_.pattern_;
    }
}

void Editor::InsertLineAt(std::size_t row, const std::string& content) {
    window_.NotifyLinesInserted(row, 1);
    if(line_snapshot_ && line_snapshot_->row_ >= row) line_snapshot_->row_ += 1;
    buffer_.InsertLine(row, content);
}

void Editor::EraseLineAt(std::size_t row) {
    window_.NotifyLinesDeleted(row, 1);
    if(line_snapshot_) {
        if(line_snapshot_->row_ == row) line_snapshot_.reset();
        else if(line_snapshot_->row_ > row) line_snapshot_->row_ -= 1;
    }
    buffer_.EraseLine(row);
}

void Editor::SplitLineAt(std::size_t row, std::size_t column) {
    window_.NotifyLineSplit(row, column);
    if(line_snapshot_) {
        if(line_snapshot_->row_ == row) line_snapshot_.reset();
        else if(line_snapshot_->row_ > row) line_snapshot_->row_ += 1;
    }
    buffer_.SplitLine(row, column);
}

void Editor::ExecuteReplaceChar(const EditorAction& action) {
    const Position p = window_.GetCursor();
    BeginEdit(p);
    const std::size_t row = p.row_;
    const std::size_t col = p.column_;
    const std::size_t count = action.count_;
    const char ch = action.ch_;

    const std::string& line = buffer_.GetLineAt(row);

    if(line.empty()) return;
    if(col >= line.size()) return;
    if(count > line.size() - col) return;

    std::string new_line = line;
    for(std::size_t i = 0; i < count; ++i) {
        new_line[col + i] = ch;
    }
    buffer_.SetLine(row, new_line);
    window_.SetCursor(buffer_, {row, col + count - 1}, false);
    if(CommitEdit()) RecordRepeat(action);
}

void Editor::ExecuteIndent(const EditorAction& action, bool right) {
    const Position start = window_.GetCursor();
    std::size_t r1 = start.row_;
    std::size_t r2 = start.row_;
    if(action.motion_.has_value()) {
        const Motion m = *action.motion_;
        Position end = ComputeMotionEnd(action);

        if(action.linewise_) {
            bool is_vertical = (m == Motion::Up || m == Motion::Down);
            if(is_vertical && end.row_ == start.row_) return;
            r1 = std::min(start.row_, end.row_);
            r2 = std::max(start.row_, end.row_);
        } else {
            if(start.row_ == end.row_ && start.column_ == end.column_) return;
            Position lo = start, hi = end;
            if(lo.row_ > hi.row_ || (lo.row_ == hi.row_ && lo.column_ > hi.column_)) {
                std::swap(lo, hi);
            }
            r1 = lo.row_;
            r2 = hi.row_;
            //exclusive 且终点为较后行的第 0 列：不包含终点行
            if(!MotionIsInclusive(m) && hi.column_ == 0 && hi.row_ > lo.row_) {
                r2 = hi.row_ - 1;
            }
            if(r2 < r1) return;
        }
    } else {
        r2 = std::min(start.row_ + action.count_ - 1, buffer_.GetLineCount() - 1);
    }
    BeginEdit({r1, 0});
    for(std::size_t r = r1; r <= r2; ++r) {
        const std::string& line = buffer_.GetLineAt(r);
        if(line.empty()) continue;

        std::size_t W = 0;
        std::size_t idx = 0;
        while(idx < line.size() && (line[idx] == ' ' || line[idx] == '\t')) {
            W = NextScreenColumn(W, line[idx]);
            ++idx;
        }

        std::size_t new_W = right ? (W + 4) : (W >= 4 ? W - 4 : 0);
        std::string new_line = std::string(new_W, ' ') + line.substr(idx);
        buffer_.SetLine(r, new_line);
    }
    const std::string& first_line = buffer_.GetLineAt(r1);
    std::size_t col = 0;
    while(col < first_line.size() && first_line[col] == ' ') ++col;
    if(col >= first_line.size()) {
        col = first_line.empty() ? 0 : first_line.size() - 1;
    }
    window_.SetCursor(buffer_, {r1, col}, false);
    if(CommitEdit()) RecordRepeat(action);
}

void Editor::RecordKey(KeyEvent key) {
    switch(key.code_) {
        case KeyCode::Character:
            recording_keys_.push_back(key.value_);
            break;
        case KeyCode::Escape:
            recording_keys_.push_back('\x1b');
            break;
        case KeyCode::Enter:
            recording_keys_.push_back('\r');
            break;
        case KeyCode::Backspace:
            recording_keys_.push_back('\x7f');
            break;
        case KeyCode::Delete:
            recording_keys_ += "\x1b[3~";
            break;
        default:
            break;
    }
}
void Editor::StopRecording() {
    if(!recording_) return;
    recording_ = false;
    char key = recording_reg_ == 0 ? '"' : recording_reg_;
    registers_[key] = Register{recording_keys_, false};
    // if(key != '"') registers_['"'] = registers_[key];
    last_recording_reg_ = recording_reg_;
    recording_keys_.clear();
    recording_reg_ = 0;
    normal_parser_.reset();
}

std::vector<KeyEvent> Editor::StringToKeys(const std::string& s) {
    std::vector<KeyEvent> keys;
    std::size_t i = 0;
    while(i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if(c == '\x1b') {
            if(i + 1 < s.size() && s[i + 1] == '[') {
                std::size_t j = i + 2;
                while(j <  s.size() && !std::isalpha(static_cast<unsigned char>(s[j])) && s[j] != '~') {
                    ++j;
                }
                if(j < s.size()) {
                    if(s[j] == '~' && j >= i + 3 && s[i + 2] == '3') {
                        keys.push_back({KeyCode::Delete, 0});
                    } else if(s[j] == 'A') keys.push_back({KeyCode::ArrowUp, 0});
                    else if(s[j] == 'B') keys.push_back({KeyCode::ArrowDown, 0});
                    else if(s[j] == 'C') keys.push_back({KeyCode::ArrowRight, 0});
                    else if(s[j] == 'D') keys.push_back({KeyCode::ArrowLeft, 0});
                    i = j + 1;
                    continue;
                }
            }
            keys.push_back({KeyCode::Escape, 0});
            ++i;
        } else if(c == '\r' || c == '\n') {
            keys.push_back({KeyCode::Enter, 0});
            ++i;
        } else if(c == '\x7f' || c == '\b') {
            keys.push_back({KeyCode::Backspace, 0});
            ++i;
        } else {
            keys.push_back({KeyEvent::Character(static_cast<char>(c))});
            ++i;
        }
    } 
    return keys;
}

void Editor::ReplayMacro(char reg, std::size_t count) {
    auto it = registers_.find(reg);
    if(it == registers_.end()) return;
    const std::string text = it->second.content_ + (it->second.linewise_ ? "\r" : "");
    if(text.empty()) return;
    auto keys = StringToKeys(text);
    if(keys.empty()) return;
    if(count == 0) count = 1;
    ++playback_depth_;
    ++macro_depth_;
    for(size_t c = 0; c < count; ++c) {
        for(const auto& k : keys) {
            ProcessKey(k);
            if(!running_) break;
        }
        if(!running_) break;
    }
    --playback_depth_;
    --macro_depth_;
    if(macro_depth_ == 0) CommitEdit();
}
// 写死我力
void Editor::ReplayLastMacro(std::size_t count) {
    if(last_recording_reg_ == 0) return;
    ReplayMacro(last_recording_reg_, count); 
}

void Editor::BeginEdit(Position restore_pos) {
    
    Position cur = window_.GetCursor();
    MaybeSnapshotLine(cur.row_, cur.column_);
    if(pending_undo_.has_value()) return;
    pending_undo_ = UndoEntry{buffer_.Snapshot(), restore_pos};
}

bool Editor::CommitEdit() {
    if(macro_depth_ > 0) return false;
    if(!pending_undo_.has_value()) return false;
    bool changed = (pending_undo_->lines_ != buffer_.Snapshot());
    if(changed) {
        undo_stack_.push_back(std::move(*pending_undo_));
        redo_stack_.clear();
    }
    pending_undo_.reset();
    return changed;
}

void Editor::MaybeSnapshotLine(std::size_t row, std::size_t col) {
    if(row >= buffer_.GetLineCount()) return;
    if(line_snapshot_.has_value() && line_snapshot_->row_ == row) return;
    line_snapshot_ = LineSnapshot{row, buffer_.GetLineAt(row), col};
}

void Editor::ExecuteUndo(std::size_t count) {
    pending_undo_.reset();
    bool did_change = false;
    if(count == 0) count = 1;
    for(std::size_t c = 0; c < count; ++c) {
        if(undo_stack_.empty()) break;
        did_change = true;
        UndoEntry entry = std::move(undo_stack_.back());
        undo_stack_.pop_back();
        redo_stack_.push_back({buffer_.Snapshot(), entry.cursor_});
        buffer_.Restore(std::move(entry.lines_));
        window_.SetCursor(buffer_, entry.cursor_, false);
    }
    if(!did_change) window_.SetCursor(buffer_, window_.GetCursor(), false);
}

void Editor::ExecuteRedo(std::size_t count) {
    pending_undo_.reset();
    if(count == 0) count = 1;
    bool did_change = false;
    for(std::size_t i = 0; i < count; ++i) {
        if(redo_stack_.empty()) break;
        did_change = true;
        UndoEntry entry = std::move(redo_stack_.back());
        redo_stack_.pop_back();
        undo_stack_.push_back({buffer_.Snapshot(), entry.cursor_});
        buffer_.Restore(std::move(entry.lines_));
        window_.SetCursor(buffer_, entry.cursor_, false);
    }
    if(!did_change) window_.SetCursor(buffer_, window_.GetCursor(), false);
}

void Editor::ExecuteUndoLine() {
    if(!line_snapshot_.has_value()) {
        window_.SetCursor(buffer_, window_.GetCursor(), false);
        return;
    }
    std::size_t row = line_snapshot_->row_;
    if(row >= buffer_.GetLineCount()) {
        line_snapshot_.reset();
        window_.SetCursor(buffer_, window_.GetCursor(), false);
        return;
    }
    std::string old_content = line_snapshot_->content_;
    std::size_t old_col = line_snapshot_->col_;
    std::string current = buffer_.GetLineAt(row);
    Position before = window_.GetCursor();
    std::size_t new_saved_col = (window_.GetCursor().row_ == row) ? window_.GetCursor().column_ : old_col;
    
    if(!pending_undo_.has_value()) {
        pending_undo_ = UndoEntry{buffer_.Snapshot(), before};
    }   
    line_snapshot_ = LineSnapshot{row, current, new_saved_col};
    buffer_.SetLine(row, old_content);
    window_.SetCursor(buffer_, {row, old_col}, false);
    CommitEdit();
}

void Editor::HandleVisual(KeyEvent key) {
    if(key.code_ == KeyCode::Escape) {
        LeaveVisual();
        return;
    }
    message_.clear();
    EditorAction action = normal_parser_.Feed(key);
    Execute(action);
}

void Editor::EnterVisual(bool line_mode, size_t count) {
    if(mode_ == Mode::Visual) {
        if(visual_.line_mode_ == line_mode) {
            ExitVisual();
        } else {
            visual_.line_mode_ = line_mode;
        }
        return;
    }
    visual_.active_ = true;
    visual_.line_mode_ = line_mode;
    visual_.start_ = window_.GetCursor();
    window_.SetVisual(!line_mode);
    mode_ = Mode::Visual;
    normal_parser_.reset();
    normal_parser_.SetVisualMode(true);
    if(count > 1) {
        if(line_mode) {
            Position p = visual_.start_;
            p.row_ = std::min(p.row_ + count - 1, buffer_.GetLineCount() - 1);
            window_.SetCursor(buffer_, p, false);
        } else {
            Position p = visual_.start_;
            for(size_t i = 0; i < count - 1; ++i) {
                const auto& line = buffer_.GetLineAt(p.row_);
                if(p.column_ + 1 < line.size()) ++p.column_;
                else if(p.row_ + 1 < buffer_.GetLineCount()) { ++p.row_; p.column_ = 0; }
                else break;
            }
            window_.SetCursor(buffer_, p, false);
        }
    }
}

void Editor::ExecuteVisualOperator(const EditorAction& action) {
    Position start = visual_.start_;
    Position end = window_.GetCursor();
    Position lo = start, hi = end;
    if(lo.row_ > hi.row_ || (lo.row_ == hi.row_ && lo.column_ > hi.column_))
        std::swap(lo, hi);
    bool line_mode = visual_.line_mode_;
    if(line_mode) {
        std::string text = buffer_.GetLines(lo.row_, hi.row_);
        // if(!text.empty()) 
        WriteRegister(action.reg_, text, true);
        if(action.kind_ == ActionKind::Yank) {
            window_.SetCursor(buffer_, {lo.row_, 0}, false);
            ExitVisual();
            return;
        }
        BeginEdit({lo.row_, 0});
        for(size_t r = hi.row_ + 1; r-- > lo.row_; ) EraseLineAt(r);
        size_t nr = std::min(lo.row_, buffer_.GetLineCount() - 1);
        if(action.kind_ == ActionKind::Change) {
            buffer_.SetLine(nr, "");
            window_.SetCursor(buffer_, {nr, 0}, true);
            ExitVisual();
            EnterInsert({nr, 0});
            return;
        }
        if(CommitEdit()) RecordVisualRepeat(action, hi, lo);
        window_.SetCursor(buffer_, {nr, 0}, false);
        ExitVisual();
        return;
    }
    ++hi.column_;
    if(hi.column_ > buffer_.GetLineAt(hi.row_).size()) {
        if(hi.row_ + 1 < buffer_.GetLineCount()) {
            ++hi.row_;
            hi.column_ = 0;
        } else {
            hi.column_ = buffer_.GetLineAt(hi.row_).size();
        }
    }
    std::string text = buffer_.GetRange(lo.row_, lo.column_, hi.row_, hi.column_);
    if(!text.empty()) WriteRegister(action.reg_, text, false);
    bool is_linewise = false;
    if(action.kind_ == ActionKind::Yank) {
        window_.SetCursor(buffer_, lo, false);
        ExitVisual();
        return;
    }
    if(text.empty()) {
        if(action.kind_ == ActionKind::Change) {
            ExitVisual();
            EnterInsert(lo);
            return;
        }
        ExitVisual();
        return;
    }
    BeginEdit(lo);
    if(lo.row_ != hi.row_) window_.NotifyLinesDeleted(lo.row_ + 1, hi.row_ - lo.row_);
    buffer_.EraseRange(lo.row_, lo.column_, hi.row_, hi.column_);
    window_.SetCursor(buffer_, lo, true);
    ExitVisual();
    if(action.kind_ == ActionKind::Change) {
        EnterInsert(lo);
        return;
    }
    if(action.kind_ == ActionKind::Delete) {
        if(CommitEdit()) RecordVisualRepeat(action, hi, lo);
    }
}

void Editor::ExitVisual() {
    visual_.active_ = false;
    mode_ = Mode::Normal;
    normal_parser_.SetVisualMode(false);
    window_.SetVisual(false);
    window_.SetCursor(buffer_, window_.GetCursor(), false);
}

void Editor::LeaveVisual() {
    ExitVisual();
    normal_parser_.reset();
}

bool Editor::IsPrefixOf(const std::string& name, const std::string& full) {
    if(name.empty() || name.size() > full.size()) return false;
    return full.compare(0, name.size(), name) == 0;
}

bool Editor::WriteFileKeepName(const std::filesystem::path& path) {
    std::filesystem::path old_path = buffer_.GetPath();
    bool had_path = !old_path.empty();
    try {
        buffer_.SaveAs(path);
    } catch(const std::exception& e) {
        message_ = e.what();
        return false;
    }

    buffer_.SetPath(had_path ? old_path : path);
    message_ = "\"" + path.string() + "\" " + std::to_string(buffer_.GetLineCount()) + "L written";
    return true;  
}

void Editor::ReloadBuffer(const std::filesystem::path& path) {
    std::error_code ec;
    bool exists = std::filesystem::exists(path, ec);
    try{
        if(exists) {
            Buffer reloaded(path);
            buffer_.Restore(reloaded.Snapshot());
        } else {
            buffer_.Restore({""});
        }
        buffer_.SetPath(path);
        buffer_.SetModified(false);
    } catch (const std::exception& e) {
        message_ = e.what();
        return;
    }
    window_.SetCursor(buffer_, {0, 0}, false);
}

void Editor::ExecuteVisualIndent(const EditorAction& action, bool right) {
    Position start = visual_.start_;
    Position end = window_.GetCursor();
    Position lo = start, hi = end;
    if(lo.row_ > hi.row_ || (lo.row_ == hi.row_ && lo.column_ > hi.column_))
        std::swap(lo, hi);
    std::size_t r1 = lo.row_;
    std::size_t r2 = hi.row_;

    BeginEdit({r1, 0});
    for(std::size_t r = r1; r <= r2; ++r){
        const std::string& line = buffer_.GetLineAt(r);
        if(line.empty()) continue;

        std::size_t W = 0;
        std::size_t idx = 0;
        while(idx < line.size() && (line[idx] == ' ' || line[idx] == '\t')) {
            W = NextScreenColumn(W, line[idx]);
            ++idx;
        }
        std::size_t new_W = right ? (W + 4) : (W >= 4 ? W - 4 : 0);
        std::string new_line = std::string(new_W, ' ') + line.substr(idx);
        buffer_.SetLine(r, new_line);
    }
    const std::string& first_line = buffer_.GetLineAt(r1);
    std::size_t col = 0;
    while(col < first_line.size() && first_line[col] == ' ') ++col;
    if(col >= first_line.size()) {
        col = first_line.empty() ? 0 : first_line.size() - 1;
    }
    window_.SetCursor(buffer_, {r1, col}, false);
    ExitVisual();
    if(CommitEdit()) RecordVisualRepeat(action, hi, lo);
}

void Editor::BeginInsertRecord(const EditorAction& action) {
    pending_insert_active_ = true;
    pending_insert_action_ = action;
    pending_insert_text_.clear();
}

void Editor::FinishInsertRecord() {
    if(!pending_insert_active_) return;
    pending_insert_active_ = false;
    last_repeat_.valid_ = true;
    last_repeat_.action_ = pending_insert_action_;
    last_repeat_.insert_text_ = pending_insert_text_;
    last_repeat_.is_visual_ = false;
    pending_insert_text_.clear();   
}

void Editor::RecordRepeat(const EditorAction& action) {
    last_repeat_.valid_ = true;
    last_repeat_.action_ = action;
    last_repeat_.insert_text_.clear();
    last_repeat_.is_visual_ = false;
}

void Editor::ExecuteRepeat(std::size_t new_count, bool has_new_count) {
    if(!last_repeat_.valid_) return;
    RepeatRecord saved = last_repeat_;
    EditorAction a = saved.action_;
    if(has_new_count) {
        a.count_ = new_count;
        a.has_count_ = true;
    }
    if(saved.is_visual_) {
        if(saved.visual_len_ == 0) return;
        visual_.active_ = true;
        visual_.line_mode_ = saved.visual_line_mode_;
        visual_.start_ = window_.GetCursor();
        mode_ = Mode::Visual;
        normal_parser_.SetVisualMode(true);
        normal_parser_.reset();
        if(saved.visual_line_mode_) {
            Position  p = window_.GetCursor();
            p.row_ = std::min(p.row_ + saved.visual_len_ - 1, buffer_.GetLineCount() - 1);
            window_.SetCursor(buffer_, p, false);
        } else {
            Position p = window_.GetCursor();
            for(std::size_t i = 0; i + 1 < saved.visual_len_; ++i) {
                const auto& line = buffer_.GetLineAt(p.row_);
                if(p.column_ + 1 < line.size()) ++p.column_;
                else if(p.row_ + 1 < buffer_.GetLineCount()) { ++p.row_; p.column_ = 0; }
                else break;
            }
            window_.SetCursor(buffer_, p, false);
        }
        ExecuteVisualOperator(a);
        return;
    }
    bool is_insert =
        a.kind_ == ActionKind::InsertBefore ||
        a.kind_ == ActionKind::InsertAfter ||
        a.kind_ == ActionKind::InsertAtLineStart ||
        a.kind_ == ActionKind::InsertAtLineEnd ||
        a.kind_ == ActionKind::InsertLineBelow ||
        a.kind_ == ActionKind::InsertLineAbove ||
        a.kind_ == ActionKind::Change;
    if(is_insert) {
        Execute(a);
        auto keys = StringToKeys(saved.insert_text_);
        for(const auto& k : keys) HandleInsert(k);
        HandleInsert({KeyCode::Escape, 0});
    } else {
        Execute(a);
    }
}

void Editor::RecordVisualRepeat(const EditorAction& action, const Position& hi, const Position& lo) {
    last_repeat_.valid_ = true;
    last_repeat_.action_ = action;
    last_repeat_.is_visual_ = true;
    last_repeat_.visual_line_mode_ = visual_.line_mode_;
    if(visual_.line_mode_) {
        last_repeat_.visual_len_ = hi.row_ - lo.row_ + 1;
    } else {
        std::size_t len = 0;
        if(lo.row_ == hi.row_) len = hi.column_ - lo.column_;
        else {
            len = buffer_.GetLineAt(lo.row_).size() - lo.column_;
            for(std::size_t r = lo.row_ + 1 ; r < hi.row_; ++r) {
                len += buffer_.GetLineAt(r).size() + 1;
            }
            len += hi.column_;
        }
        last_repeat_.visual_len_ = len;
    }
}
} // namespace sjtu

