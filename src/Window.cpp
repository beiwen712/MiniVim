#include "Window.hpp"
#include "TextLayout.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <iostream>

namespace sjtu {

namespace{
enum class CharClass { Space, Word, Punct };

CharClass ClassOf(char c) {
    auto uc = static_cast<unsigned char>(c);
    if(c == ' ' || c == '\t') return CharClass::Space;
    if(std::isalnum(uc) || c == '_') return CharClass::Word;
    return CharClass::Punct;
} 

CharClass BigClassOf(char c) {
    return (c == ' ' || c == '\t') ? CharClass::Space : CharClass::Word;
}

Position NextWordEnd(const Buffer& b, Position p, bool big) {
    auto cls = big ? BigClassOf : ClassOf;
    size_t row = p.row_, col = p.column_;
    const size_t line_count = b.GetLineCount();
    {
        const auto& line = b.GetLineAt(row);
        if (col < line.size() && cls(line[col]) != CharClass::Space) {
            auto cur = cls(line[col]);
            bool at_end = (col + 1 >= line.size()) || cls(line[col + 1]) != cur;
            if (at_end) ++col;
        }
    }
    
    while (true) {
        const auto& line = b.GetLineAt(row);
        while (col < line.size() && cls(line[col]) == CharClass::Space) ++col;
        if (col < line.size()) {
            auto cur = cls(line[col]);
            while (col + 1 < line.size() && cls(line[col + 1]) == cur) ++col;
            return {row, col};
        }
        if (row + 1 >= line_count) {
            const auto& last = b.GetLineAt(line_count - 1);
            return {line_count - 1, last.empty() ? 0 : last.size() - 1};
        }
        ++row; col = 0;
    }
}

Position PrevWordStart(const Buffer& b, Position p, bool big) {
    auto cls = big ? BigClassOf : ClassOf;
    size_t row = p.row_, col = p.column_;
    while(true) {
        
        if(col > 0) --col;
        else {
            if(row == 0) return {0, 0};
            --row;
            const auto& line = b.GetLineAt(row);
            if(line.empty()) return {row, 0};
            col = line.size(); 
            if(col) --col;
        }
        const auto& line = b.GetLineAt(row);
        if(line.empty()) return {row, 0};

        while(col > 0 && cls(line[col]) == CharClass::Space) --col;
        if(cls(b.GetLineAt(row)[col]) != CharClass::Space) {
            auto cur = cls(b.GetLineAt(row)[col]);
            while(col > 0 && cls(b.GetLineAt(row)[col - 1]) == cur) --col;
            return {row, col};
        }
    }
}

Position PrevWordEnd(const Buffer& b, Position p, bool big) {
    auto cls = big ? BigClassOf : ClassOf;
    size_t row = p.row_, col = p.column_;

    while(true) {
        if(col > 0) --col;
        else {
            if(row == 0) return {0, 0};
            --row;
            const auto& l = b.GetLineAt(row);
            if(l.empty()) return {row, 0};
            col = l.size() - 1;
        }

        const auto& line = b.GetLineAt(row);
        if(line.empty()) return {row, 0};

        while(cls(line[col]) == CharClass::Space) {
            if(col == 0) break;
            --col;
        }
        if(cls(line[col]) == CharClass::Space) continue;

        auto cur = cls(line[col]);
        bool at_end = (col + 1 >= line.size()) || cls(line[col + 1]) != cur;
        if(at_end) return {row, col};

        while(col > 0 && cls(line[col - 1]) == cur) --col;
    }
}
Position NextWordStart(const Buffer& b, Position p, bool big) {
    auto cls = big ? BigClassOf : ClassOf;
    std::size_t row = p.row_, col = p.column_;
    const std::size_t line_count = b.GetLineCount();

    const auto& line = b.GetLineAt(row);
    if(col < line.size() && cls(line[col]) != CharClass::Space) {
        auto cur = cls(line[col]);
        while(col < line.size() && cls(line[col]) == cur) ++col;
    }

    while(col < line.size() && cls(line[col]) == CharClass::Space) ++col;
    if(col < line.size()) return {row, col};
    
    while(row + 1 < line_count) {
        ++row; col = 0;
        const auto& l = b.GetLineAt(row);
        if(l.empty()) return {row, 0};
        while(col < l.size() && cls(l[col]) == CharClass::Space) ++col;
        if(col < l.size()) return {row, col};
    }
    const auto& last = b.GetLineAt(line_count - 1);
    return {line_count - 1, last.empty() ? 0 : last.size() - 1};
}

}

void Window::Resize(ScreenSize terminal_size) {
    //底部留一行给命令或提示,其余作为正文区域;正文行数和列数都至少取1
    //修改视口即可
    viewport_.rows_ = std::max<std::size_t>(1, terminal_size.rows_ - 1);
    viewport_.columns_ = std::max<std::size_t>(1, terminal_size.columns_);
    
    // throw std::runtime_error("Not implemented.");
}

void Window::ApplyMotion(const Buffer& buffer, Motion motion) {
    //1. 根据方向调用对应的移动函数,Basic中每次移动一步,在Advanced中你可以改变count/添加别的case
    //2. 将行列限制在Normal模式的合法范围内(Buffer应始终至少有一行)
    //3. 调整视口,让移动后的光标可见(EnsureCursorVisible)
    ApplyMotion(buffer, motion, 1, false);

}

void Window::ApplyMotion(const Buffer& buffer, Motion motion, std::size_t count, bool has_count) {
    if(count == 0) count = 1;
    switch(motion) {
        case Motion::Left:
            MoveLeft(buffer, count); break ;
        case Motion::Right:
            MoveRight(buffer, count); break ;
        case Motion::Up:
            MoveUp(buffer, count); break ;
        case Motion::Down:
            MoveDown(buffer, count); break ;
        case Motion::LineStart:
            MoveLineStart(buffer); break;
        case Motion::LineFirstNonBlank:
            MoveFirstNonBlank(buffer); break;
        case Motion::LineEnd:
            if(count > 1) {
                if(cursor_.row_ + 1 >= buffer.GetLineCount()) {
                    desired_column_ = std::numeric_limits<size_t>::max();
                    break;
                }
                MoveDown(buffer, count - 1);
            }
            MoveLineEnd(buffer); break;
        case Motion::FileStart:
            MoveFileStart(buffer, count, has_count); break;
        case Motion::FileEnd:
            MoveFileEnd(buffer, count, has_count); break;
        //词移动
        case Motion::WordForward:
            MoveWordForward(buffer, count, false); break;
        case Motion::BigWordForward:
            MoveWordForward(buffer, count, true); break;
        case Motion::WordEnd:
            MoveWordEnd(buffer, count, false); break;
        case Motion::BigWordEnd:
            MoveWordEnd(buffer, count, true); break;
        case Motion::WordBackward:
            MoveWordBackward(buffer, count, false); break;
        case Motion::BigWordBackward:
            MoveWordBackward(buffer, count, true); break;
        case Motion::WordEndBackward:
            MoveWordEndBackward(buffer, count, false); break;
        case Motion::BigWordEndBackward:
            MoveWordEndBackward(buffer, count, true); break;
        case Motion::MatchingBracket: 
            if(has_count) {
                MovePercent(buffer, count);
            } else {
                MoveMatchingBracket(buffer);
            }
            break;
        // ...
        default:
            break; //Advanced
    }
    // 2
    EnsureCursorVisible(buffer);
}

void Window::EnsureCursorVisible(const Buffer& buffer) {
    //1. 光标高于或低于可见区域时,调整top_,使光标刚好进入区域
    //2. 把光标的字符下标换算成显示列,再用相同思路调整left_
    const size_t rows = (viewport_.rows_ == 0) ? 1 : viewport_.rows_;
    const size_t cols = (viewport_.columns_ == 0) ? 1 : viewport_.columns_;
    const size_t total = buffer.GetLineCount();
    if(total == 0) return;
    if(cursor_.row_ >= total) cursor_.row_ = total - 1;

    if(cursor_.row_ < viewport_.top_) { // 向上
        viewport_.top_ = cursor_.row_;
    } else if(cursor_.row_ >= viewport_.top_ + rows) { //向下
        viewport_.top_ = cursor_.row_ - rows + 1;
    }
//    const size_t max_top = (total > rows) ? (total - rows) : 0;
//    if(viewport_.top_ > max_top) viewport_.top_ = max_top;
    const auto& line = buffer.GetLineAt(cursor_.row_);
    const size_t cell = CursorRenderColumn(buffer);
    const size_t width_ = BufferColumnToRenderColumn(line, line.size());
    const size_t extent = std::max(width_, cell + 1);
    if(extent <= cols) { viewport_.left_ = 0; }
    else {
        if(cell < viewport_.left_) {
            viewport_.left_ = cell;
        } else if(cell >= viewport_.left_ + cols) {
            viewport_.left_ = cell - cols + 1;
        }
        size_t max_left = width_ - cols;
        if(viewport_.left_ > max_left) {
            viewport_.left_ = max_left;
        }
    }
}

const Position& Window::GetCursor() const {
    //返回当前光标位置的只读引用
    return cursor_;
    // throw std::runtime_error("Not implemented.");
}

const Viewport& Window::GetViewport() const {
    //返回当前可见区域的只读引用,供Renderer绘制
    return viewport_;
//    throw std::runtime_error("Not implemented.");
}


void Window::SetCursor(const Buffer& buffer, Position position, bool allow_line_end) {
    //1. 先限制行号,再根据该行长度和allow_line_end限制列号
    cursor_.row_ = std::min(position.row_, buffer.GetLineCount()-1);

    size_t line_len = buffer.GetLineAt(cursor_.row_).size();
    size_t max_col = allow_line_end ? line_len : (line_len == 0 ? 0:line_len - 1);
    cursor_.column_ = std::min(position.column_, max_col);
    caret_after_text = allow_line_end && cursor_.column_ >= line_len;
    //2. 用新位置更新上下移动时的目标显示列
    ResetDesiredColumn(buffer);
    // desired_column_ = BufferColumnToRenderColumn(buffer.GetLineAt(cursor_.row_), cursor_.column_);
    //3. 调整视口,保证光标可见
    EnsureCursorVisible(buffer);
    // throw std::runtime_error("Not implemented.");
}


void Window::MoveLeft(const Buffer& buffer, std::size_t count) {
    //向左移动count个字符,最多到行首,并更新目标显示列
    const auto& line = buffer.GetLineAt(cursor_.row_);
    size_t old = cursor_.column_;
    cursor_.column_ = (cursor_.column_ >= count) ? cursor_.column_ - count : 0;
    caret_after_text = (visual_cursor_ && cursor_.column_ >= line.size());
    if(cursor_.column_ != old)
        ResetDesiredColumn(buffer);
    // throw std::runtime_error("Not implemented.");
}

void Window::MoveRight(const Buffer& buffer, std::size_t count) {
    //向右移动count个字符,最多到最后一个字符,并更新目标显示列
    size_t line_len = buffer.GetLineAt(cursor_.row_).size();
    size_t max_col = visual_cursor_ ? line_len : ((line_len==0) ? 0 : line_len - 1);
    size_t old = cursor_.column_;
    cursor_.column_ = std::min(cursor_.column_ + count, max_col);
    auto line = buffer.GetLineAt(cursor_.row_);
    caret_after_text = (visual_cursor_ && cursor_.column_ >= line.size());
    if(old != cursor_.column_)
        ResetDesiredColumn(buffer);
    // throw std::runtime_error("Not implemented.");
}


void Window::MoveUp(const Buffer& buffer, std::size_t count) {
    //先算目标行,最多到第一行,再将期望的显示列换算成目标行的字符下标
    if(cursor_.row_ >= count) cursor_.row_ -= count;
    else cursor_.row_ = 0;
    const std::string& line=buffer.GetLineAt(cursor_.row_);
    
    std::size_t col = RenderColumnToBufferColumn(line, desired_column_);
    std::size_t max_col = caret_after_text ? line.size() : (line.empty() ? 0 : line.size() - 1);
    col = std::min(col, max_col);
    cursor_.column_ = col;
    caret_after_text = (visual_cursor_ && col >= line.size());
    //经过短行时不要更新desired_screen_column_,这样继续移动到长行时能回到原来的列
    // throw std::runtime_error("Not implemented.");
}

void Window::MoveDown(const Buffer& buffer, std::size_t count) {
    //先算目标行,最多到最后一行,再根据desired_screen_column_寻找目标字符
    //与向上移动一样,保留期望显示列
    std::size_t last_row = buffer.GetLineCount() - 1;
    if(cursor_.row_ + count <= last_row) {
        cursor_.row_ += count;
    } else {
        cursor_.row_ = last_row;
    }
    const std::string& line=buffer.GetLineAt(cursor_.row_);
    std::size_t col = RenderColumnToBufferColumn(line, desired_column_);
    std::size_t max_col = caret_after_text ? line.size() : (line.empty() ? 0 : line.size() - 1);
    col = std::min(col, max_col);
    if(desired_column_ == std::numeric_limits<size_t>::max()) {
        std::size_t col = line.size();
    }
    cursor_.column_ = col;
    caret_after_text = (visual_cursor_ && col >= line.size());
    // throw std::runtime_error("Not implemented.");
}

// o / ^ / $
void Window::ResetDesiredColumn(const Buffer& b) {
    desired_column_ = CursorRenderColumn(b);
}

void Window::MoveLineStart(const Buffer& b) {
    cursor_.column_ = 0;
    ResetDesiredColumn(b);
}

void Window::MoveFirstNonBlank(const Buffer& b) {
    const auto& line = b.GetLineAt(cursor_.row_);
    size_t i = 0;
    // ?
    while(i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    if(i >= line.size()) {
        i = line.size() ? line.size() - 1 : 0;
    }
    cursor_.column_ = i;
    ResetDesiredColumn(b);
}

void Window::MoveLineEnd(const Buffer& b) {
    const auto& line = b.GetLineAt(cursor_.row_);
    cursor_.column_ = visual_cursor_ ? line.size() : (line.empty() ? 0 : line.size() - 1);
    desired_column_ = std::numeric_limits<size_t>::max();
    caret_after_text = (visual_cursor_ && cursor_.column_ >= line.size());
}

void Window::ClampCursor(const Buffer& b) {
    const auto& line = b.GetLineAt(cursor_.row_);
    size_t col = RenderColumnToBufferColumn(line, desired_column_);
    std::size_t max_col = visual_cursor_ ? line.size() : (line.empty() ? 0 : line.size() - 1);
    cursor_.column_ = std::min(col, max_col);
    caret_after_text = (visual_cursor_ && col >= line.size());
} 
void Window::MoveFileStart(const Buffer& b, size_t count, bool has_count) {
    size_t row;
    if(!has_count) {
        row = 0;
    } else {
        row = std::min(count - 1, b.GetLineCount() - 1);
    }
    cursor_.row_ = row;
    MoveFirstNonBlank(b);
}
void Window::MoveFileEnd(const Buffer& b, size_t count, bool has_count) {
    size_t row;
    if(!has_count) {
        row = b.GetLineCount() - 1;
    } else {
        row = std::min(count - 1, b.GetLineCount() - 1);
    }
    cursor_.row_ = row;
    MoveFirstNonBlank(b);
}

void Window::MoveWordForward(const Buffer& b, std::size_t count, bool big) {
    if(count == 0) count = 1;
    for(std::size_t i = 0; i < count; ++i) {
        Position next = NextWordStart(b, cursor_, big);
        if(next.row_ == cursor_.row_ && next.column_ == cursor_.column_) break;
        cursor_ = next;
    }
        
    ResetDesiredColumn(b);
    EnsureCursorVisible(b);
}

void Window::MoveWordEnd(const Buffer& b, std::size_t count, bool big) {
    if (count == 0) count = 1;
    for (std::size_t i = 0; i < count; ++i) {
        Position next = NextWordEnd(b, cursor_, big);
        if (next.row_ == cursor_.row_ && next.column_ == cursor_.column_) break;
        cursor_ = next;
    }
    ResetDesiredColumn(b);
    EnsureCursorVisible(b);
}

void Window::MoveWordBackward(const Buffer& b, std::size_t count, bool big) {
    if (count == 0) count = 1;
    for (std::size_t i = 0; i < count; ++i) {
        Position next = PrevWordStart(b, cursor_, big);
        if (next.row_ == cursor_.row_ && next.column_ == cursor_.column_) break;
        cursor_ = next;
    }
    ResetDesiredColumn(b);
    EnsureCursorVisible(b);
}

void Window::MoveWordEndBackward(const Buffer& b, std::size_t count, bool big) {
    if (count == 0) count = 1;
    for (std::size_t i = 0; i < count; ++i) {
        Position next = PrevWordEnd(b, cursor_, big);
        if (next.row_ == cursor_.row_ && next.column_ == cursor_.column_) break;
        cursor_ = next;
    }
    ResetDesiredColumn(b);
    EnsureCursorVisible(b);
}

void Window::MoveMatchingBracket(const Buffer& b) {
    static const std::string opens = "([{";
    static const std::string closes = ")]}";
    size_t row = cursor_.row_;
    size_t col = cursor_.column_;
    std::optional<Position> start;
    char ch = 0;
    while(row < b.GetLineCount()) {
        const auto& line = b.GetLineAt(row);
        while(col < line.size()) {
            if(opens.find(line[col]) != std::string::npos ||
            closes.find(line[col]) != std::string::npos) {
                start = Position{row, col};
                ch = line[col];
                break;
            }
            ++col;
        }
        if(start) break;
        ++row;
        col = 0;
    }
    if(!start) return;

    bool forward = opens.find(ch) != std::string::npos;
    char target = ch;
    char match = '\0';
    if(forward) {
        match = closes[opens.find(ch)];
    } else {
        match = opens[closes.find(ch)];
    }

    size_t depth = 0;
    if(forward) {
        for(size_t r = start->row_; r < b.GetLineCount(); ++r) {
            const auto& line = b.GetLineAt(r);
            size_t c = (r == start->row_) ? start->column_ : 0;
            for(; c < line.size(); ++c) {
                if(line[c] == target) ++depth;
                else if(line[c] == match) {
                    if(depth == 1) {
                        cursor_ = {r, c};
                        ResetDesiredColumn(b);
                        EnsureCursorVisible(b);
                        return;
                    }
                    --depth;
                }
            }
        }
    } else {
        size_t r = start->row_;
        size_t c = start->column_;
        while(true) {
            const auto& line = b.GetLineAt(r);
            if(line[c] == target) ++depth;
            else if(line[c] == match) {
                if(depth == 1) {
                    cursor_ = {r, c};
                    ResetDesiredColumn(b);
                    EnsureCursorVisible(b);
                    return;
                }
                --depth;
            }
            if(c > 0) {
                --c;
            } else {
                while(true) {
                    // 跳过空行
                    if(r == 0) return;
                    --r;
                    c = b.GetLineAt(r).size();
                    if(c > 0) {--c; break;}
                }
            }
        }
    }
}

void Window::MovePercent(const Buffer& b, size_t count) {
    if(count == 0 || count > 100) return;
    size_t total = b.GetLineCount();
    size_t target;
    if(count == 100) {
        target = total;
    } else {
        target = (count * total + 99) / 100;
    }
    if(target == 0) target = 1;
    if(target > total) target = total;
    cursor_.row_ = target - 1;
    const auto& line = b.GetLineAt(cursor_.row_);
    size_t i = 0;
    while(i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    if(i >= line.size()) i = line.empty() ? 0 : line.size() - 1;
    cursor_.column_ = i;
    ResetDesiredColumn(b);
    EnsureCursorVisible(b);
}
void Window::MoveToLineKeepVisualColumn(const Buffer& b, std::size_t row) {
    cursor_.row_ = std::min(row, b.GetLineCount() - 1);
    const auto& line = b.GetLineAt(cursor_.row_);

    std::size_t col = RenderColumnToBufferColumn(line, desired_column_);
    std::size_t max_col = visual_cursor_ ? line.size() : (line.empty() ? 0 : line.size() - 1);
    cursor_.column_ = std::min(col, max_col);
    caret_after_text = (visual_cursor_ && col >= line.size());
    EnsureCursorVisible(b);
}
void Window::SetMark(char name) {
    if(name >= 'a' && name <= 'z') {
        marks_[name] = cursor_;
    }
}
std::optional<Position> Window::GetMark(char name) const {
    auto it = marks_.find(name);
    if(it == marks_.end()) return std::nullopt;
    return it->second;
}
void Window::NotifyLinesInserted(std::size_t row, std::size_t count) {
    for(auto& [name, pos] : marks_) {
        if(pos.row_ >= row) pos.row_ += count;
    }
}
void Window::NotifyLinesDeleted(std::size_t row, std::size_t count) {
    for(auto it = marks_.begin(); it != marks_.end(); ) {
        if(it->second.row_ >= row && it->second.row_ < row + count) {
            it = marks_.erase(it);
        } else if(it->second.row_ >= row + count) {
            it->second.row_ -= count;
            ++it;
        } else {
            ++it;
        }
    }
}
void Window::NotifyLineSplit(std::size_t row, std::size_t column) {
    for(auto& [name, pos] : marks_) {
        if(pos.row_ > row) {
            pos.row_ += 1;
        } 
    }
}
void Window::NotifyLineJoined(std::size_t row, std::size_t row_len, bool added_space, bool next_empty) {
    for(auto it = marks_.begin(); it != marks_.end(); ) {
        if(it->second.row_ == row + 1) {
            it->second.row_ = row;
            it->second.column_ = row_len + (added_space ? 1 : 0) + it->second.column_;
            ++it;
        } else if(it->second.row_ > row + 1) {
            it->second.row_ -= 1;
            ++it;
        } else {
            ++it;
        }
    }
}
size_t Window::CursorRenderColumn(const Buffer& b) const{
    const auto& line = b.GetLineAt(cursor_.row_);
    if(caret_after_text && cursor_.column_ >= line.size()) 
        return BufferColumnToRenderColumn(line, line.size());
    return BufferColumnToCursorColumn(line, cursor_.column_);
}
// ==== 辅助：找到光标所在（或其后第一个）word/WORD 的 [词首，词尾] ====
static void WordExtentAt(const Buffer& b, Position pos, bool big, size_t& ws, size_t& we) {
    const auto& line = b.GetLineAt(pos.row_);
    size_t sz = line.size();
    if(sz == 0) { ws = we = pos.column_; return; }
    if(pos.column_ >= sz) pos.column_ = sz - 1;
    auto cls = big ? BigClassOf : ClassOf;
    if(cls(line[pos.column_]) == CharClass::Space) {
        // 找下一个
    /*    while(pos.column_ < sz && cls(line[pos.column_]) == CharClass::Space) ++pos.column_;
        if(pos.column_ >= sz) {
            pos.column_ = sz - 1;
            while(pos.column_ > 0 && cls(line[pos.column_]) == CharClass::Space) --pos.column_;
            if(cls(line[pos.column_]) == CharClass::Space) { ws = we = pos.column_; return; }
        }*/
        size_t s2 = pos.column_, e2 = pos.column_;
        while(s2 > 0 && cls(line[s2 - 1]) == CharClass::Space) --s2;
        while(e2 + 1 < sz && cls(line[e2 + 1]) == CharClass::Space) ++e2;
        ws = s2; we = e2; return;
    }
    size_t s = pos.column_;
    while(s > 0 && cls(line[s - 1]) == cls(line[s])) --s;
    size_t e = pos.column_;
    while(e + 1 < sz && cls(line[e + 1]) == cls(line[e])) ++e;
    ws = s; we = e;
}
// ==== iw / aw / iW / aW ====
Window::TextRange Window::WordObj(const Buffer& b, size_t count, bool big, bool inner) {
    Position cur = cursor_;
    const auto& line = b.GetLineAt(cur.row_);
    size_t sz = line.size();
    size_t ws, we;
    WordExtentAt(b, cur, big, ws, we);
    bool ok = true;
    for(size_t i = 1; i < count; ++i) {
        size_t p = we + 1;
        if(p >= sz) { ok = false; break; }
        if(inner) { we = RunEnd(line, p, big); continue; }
        size_t e = p;
        while(e < sz && (line[e] == ' ' || line[e] == '\t')) ++e;
        if(e >= sz) { ok = false; break; }
        we = RunEnd(line, e, big);
    /*    Position probe = NextWordStart(b, {cur.row_, we}, big);
        if(probe.row_ != cur.row_ || probe.column_ <= we) break;
        //不跨行
        size_t nws, nwe;
        WordExtentAt(b, probe, big, nws, nwe);
        we = nwe; */
    }
    if(!ok) return { cur, cur };
    if(!inner) {
        size_t trail = we + 1;
        while(trail < sz && (line[trail] == ' ' || line[trail] == '\t')) ++trail;
        if(trail > we + 1) { we = trail - 1; }
        else { while(ws > 0 && (line[ws - 1] == ' ' || line[ws - 1] == '\t')) --ws; }
    }
    return { {cur.row_, ws}, {cur.row_, we + 1} };
}
// ==== ib / ab / iB / aB / i[ / a[ ====
Window::TextRange Window::BlockObj(const Buffer& b, size_t count, char open, char close, bool inner) {
    if(count == 0) count = 1;
    auto find_open_before = [&](Position start) -> std::optional<Position> {
        size_t depth = 0;
        for(size_t r = start.row_ + 1; r > 0; ) {
            --r;
            const auto& line = b.GetLineAt(r);
            size_t c = (r == start.row_) ? start.column_ : line.size();
            while(c > 0) {
                --c;
                if(line[c] == close) ++depth;
                else if(line[c] == open) {
                    if(depth == 0) return Position{r, c};
                    --depth;
                }
            }
        }
        return std::nullopt;
    };
    auto find_open_after = [&](Position start) -> std::optional<Position> {
        for(size_t r = start.row_; r < b.GetLineCount(); ++r) {
            const auto& line = b.GetLineAt(r);
            size_t c = (r == start.row_) ? start.column_ : 0;
            while(c < line.size()) {
                if(line[c] == open) return Position{r, c};
                ++c;
            }
        }
        return std::nullopt;
    };
    auto find_close = [&](Position opos) -> std::optional<Position> {
        size_t depth = 1;
        for(size_t r = opos.row_; r < b.GetLineCount(); ++r) {
            const auto& line = b.GetLineAt(r);
            size_t c = (r == opos.row_) ? opos.column_ + 1 : 0;
            for(; c < line.size(); ++c) {
                if(line[c] == open) ++depth;
                else if(line[c] == close) {
                    --depth;
                    if(depth == 0) return Position{r, c};
                }
            }
        }
        return std::nullopt;
    };
    //1.
    std::optional<Position> op;
    const auto& line = b.GetLineAt(cursor_.row_);
    if(cursor_.column_ < line.size() && line[cursor_.column_] == open) {
        op = cursor_;
    }
    if(!op.has_value()) {
        op = find_open_before(cursor_);
    }
    if(!op.has_value()) {
        op = find_open_after(cursor_);
    }
    if(!op.has_value()) return {cursor_, cursor_};
    std::optional<Position> cl = find_close(*op);
    if(!cl.has_value()) return {cursor_, cursor_};
    for(size_t k = 1; k < count; ++k) {
        std::optional<Position> outer = find_open_before(*op);
        if(!outer.has_value()) break;
        op = outer;
        cl = find_close(*op);
        if(!cl.has_value()) break;
    }
    if(!cl.has_value()) return {cursor_, cursor_};
    if(inner) return { {op->row_, op->column_ + 1}, {cl->row_, cl->column_} };
    return { {op->row_, op->column_}, {cl->row_, cl->column_ + 1} };
}
Window::TextRange Window::ParaObj(const Buffer& b, size_t count, bool inner) {
    auto blank = [&](size_t r)->bool {
        if(r >= b.GetLineCount()) return true;
        for(char c : b.GetLineAt(r)) 
            if(c != ' ' && c != '\t') return false;
        return true;
    };
    size_t row = cursor_.row_;
    if(blank(row)) return { {row, 0}, {row, b.GetLineAt(row).size()} };

    size_t first = row;
    while(first > 0 && !blank(first - 1)) --first;
    size_t last = row;
    while(last + 1 < b.GetLineCount() && !blank(last + 1)) ++last;
    for(size_t i = 1; i < count; ++i) {
        size_t nr = last + 1;
        while(nr < b.GetLineCount() && blank(nr)) ++nr;
        if(nr >= b.GetLineCount()) break;
        while(nr + 1 < b.GetLineCount() && !blank(nr + 1)) ++nr;
        last = nr;
    }
    return { {first, 0}, {last, b.GetLineAt(last).size()} };
}
// ==== i" / a" ====
Window::TextRange Window::QuoteObj(const Buffer& b, size_t count, bool inner, char quote) {
    const auto& line = b.GetLineAt(cursor_.row_);
    size_t col = cursor_.column_;

    std::vector<size_t> quotes;
    for(size_t c = 0; c < line.size(); ++c) {
        if(line[c] == quote) quotes.push_back(c);
    }
    if(quotes.size() < 2) return {cursor_, cursor_};
    size_t pair_first = std::string::npos, pair_last = std::string::npos;
    for(size_t i = 0; i + 1 < quotes.size(); i += 2) {
        if(col >= quotes[i] && col <= quotes[i + 1]) {
            pair_first = quotes[i];
            pair_last = quotes[i + 1];
            break;
        }
    }
    if(pair_first == std::string::npos) {
        for(size_t i = 0; i + 1 < quotes.size(); i += 2) {
            if(quotes[i] > col) {
                pair_first = quotes[i];
                pair_last = quotes[i + 1];
                break;
            }
        }
    }
    if(pair_first == std::string::npos) return {cursor_, cursor_};
    if(inner) return { {cursor_.row_, pair_first + 1}, {cursor_.row_, pair_last} };
    while(pair_last + 1 < line.size() && (line[pair_last + 1] == ' ' || line[pair_last + 1] == '\t')) pair_last++;
    return { {cursor_.row_, pair_first}, {cursor_.row_, pair_last + 1} };
}
Window::TextRange Window::GetTextObjectRange(const Buffer& b, Motion m, size_t count, char quote) {
    switch(m) {
        case Motion::InnerWord:    return WordObj(b, count, false, true);
        case Motion::AWord:        return WordObj(b, count, false, false);
        case Motion::InnerWORD:    return WordObj(b, count, true,  true);
        case Motion::AWORD:        return WordObj(b, count, true,  false);
        case Motion::InnerParen:   return BlockObj(b, count, '(', ')', true);
        case Motion::AParen:       return BlockObj(b, count, '(', ')', false);
        case Motion::InnerBracket: return BlockObj(b, count, '[', ']', true);
        case Motion::ABracket:     return BlockObj(b, count, '[', ']', false);
        case Motion::InnerBrace:   return BlockObj(b, count, '{', '}', true);
        case Motion::ABrace:       return BlockObj(b, count, '{', '}', false);
        case Motion::InnerAngle:   return BlockObj(b, count, '<', '>', true);
        case Motion::AAngle:       return BlockObj(b, count, '<', '>', false);
        case Motion::InnerParagraph: return ParaObj(b, count, true);
        case Motion::AParagraph:     return ParaObj(b, count, false);
        case Motion::InnerQuote:   return QuoteObj(b, count, true, quote);
        case Motion::AQuote:       return QuoteObj(b, count, false, quote);
        default: return {cursor_, cursor_};
    }
}

size_t Window::RunEnd(const std::string& ln, size_t p, bool big) {
    auto cls = big ? BigClassOf : ClassOf;
    size_t e = p;
    while(e + 1 < ln.size() && cls(ln[e + 1]) == cls(ln[p])) ++e;
    return e;
}
void Window::ScrollToTop(const Buffer& b) {
/*    size_t rows = viewport_.rows_ == 0 ? 1 : viewport_.rows_;
    size_t total = b.GetLineCount();
    size_t max_top = total > rows ? total - rows : 0;
    viewport_.top_ = std::min(cursor_.row_, max_top);*/
    viewport_.top_ = cursor_.row_;
}

void Window::ScrollToCenter(const Buffer& b) {
    size_t rows = viewport_.rows_ == 0 ? 1 : viewport_.rows_;
    size_t total = b.GetLineCount();
    size_t max_top = total > rows ? total - rows : 0;
    size_t half = rows / 2;
    size_t target = cursor_.row_ >= half ? cursor_.row_ - half : 0;
    viewport_.top_ = std::min(target, max_top);
}
void Window::ScrollToBottom(const Buffer& b) {
    size_t rows = viewport_.rows_ == 0 ? 1 : viewport_.rows_;
    size_t total = b.GetLineCount();
    size_t max_top = total > rows ? total - rows : 0;
    size_t target = cursor_.row_ >= rows - 1 ? cursor_.row_ - (rows - 1) : 0;
    viewport_.top_ = std::min(target, max_top);

}
void Window::ScrollByLines(const Buffer& b, long long delta) {
    size_t rows = viewport_.rows_ == 0 ? 1 : viewport_.rows_;
    size_t total = b.GetLineCount();
    size_t max_top = total - 1;
    long long new_top = static_cast<long long>(viewport_.top_) + delta;
    if(new_top < 0) new_top = 0;
    if(new_top > max_top) new_top = static_cast<long long>(max_top);
    viewport_.top_ = static_cast<size_t>(new_top);
    if(cursor_.row_ < viewport_.top_) {
        cursor_.row_ = viewport_.top_;
        ClampCursor(b);
        // ResetDesiredColumn(b);
    } else if(cursor_.row_ >= viewport_.top_ + rows) {
        cursor_.row_ = viewport_.top_ + rows - 1;
        ClampCursor(b);
        // ResetDesiredColumn(b);
    }
}
void Window::ScrollHalfScreen(const Buffer& b, bool down, size_t count, bool has_explicit_count) {
    size_t rows = viewport_.rows_ == 0 ? 1 : viewport_.rows_;
    size_t step = has_explicit_count ? count : std::max<size_t>(1, rows / 2);
    size_t total = b.GetLineCount();
    size_t max_top = total > rows ? total - rows : 0;
    
    if(down) {
        size_t new_top = std::min(viewport_.top_ + step, max_top);
        // size_t actual = new_top - viewport_.top_;
        size_t new_row = std::min(cursor_.row_ + step, total - 1);
        // if(new_row < new_top) new_row = new_top;
        viewport_.top_ = new_top;
        cursor_.row_ = new_row;
    } else {
        size_t new_top = viewport_.top_ > step ? viewport_.top_ - step : 0;
        // size_t actual = viewport_.top_ - new_top;
        size_t new_row = cursor_.row_ > step ? cursor_.row_ - step : 0;
        // if(new_row < new_top) new_row = new_top;
        viewport_.top_ = new_top;
        cursor_.row_ = new_row;
    }
    ClampCursor(b);
    ResetDesiredColumn(b);
    EnsureCursorVisible(b);
}
} // namespace sjtu
