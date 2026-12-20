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
    const size_t max_top = (total > rows) ? (total - rows) : 0;
    if(viewport_.top_ > max_top) viewport_.top_ = max_top;
    const auto& line = buffer.GetLineAt(cursor_.row_);
    const size_t cell = CursorRenderColumn(buffer);
    const size_t width_ = BufferColumnToRenderColumn(line, line.size());
    const size_t extent = std::max(width_, cell + 1);
    if(extent <= cols) { viewport_.left_ = 0; }
    else if(cell < viewport_.left_ || cell >= viewport_.left_ + cols) {
        viewport_.left_ = (cell >= cols / 2) ? (cell - cols / 2) : 0;
    }

/*    const std::string& line = buffer.GetLineAt(cursor_.row_);
    size_t cursor_render_col = CursorRenderColumn(buffer);
    size_t line_render_width = BufferColumnToRenderColumn(line, line.size());
    const size_t extent = line_render_width + (caret_after_text ? 1 : 0);   
    if(extent <= viewport_.columns_) {
        viewport_.left_ = 0;
    } else {   
        if(cursor_render_col < viewport_.left_) {
            viewport_.left_ = cursor_render_col;
        } else if(cursor_render_col >= viewport_.left_ + viewport_.columns_) {
            viewport_.left_ = cursor_render_col - viewport_.columns_ + 1;
        }
        size_t max_left = extent - viewport_.columns_;
        if(viewport_.left_ > max_left) {
            viewport_.left_ = max_left;
        }
    } */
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
    if(cursor_.column_ != old)
        ResetDesiredColumn(buffer);
    // throw std::runtime_error("Not implemented.");
}

void Window::MoveRight(const Buffer& buffer, std::size_t count) {
    //向右移动count个字符,最多到最后一个字符,并更新目标显示列
    size_t line_len = buffer.GetLineAt(cursor_.row_).size();
    size_t max_col = (line_len==0) ? 0 : line_len - 1;
    size_t old = cursor_.column_;
    cursor_.column_ = std::min(cursor_.column_ + count, max_col);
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
    std::size_t max_col = line.empty() ? 0 : line.size() - 1;
    cursor_.column_ = std::min(col, max_col);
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
    std::size_t max_col = line.empty() ? 0 : line.size() - 1;
    cursor_.column_ = std::min(col, max_col);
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
    cursor_.column_ = line.empty() ? 0 : line.size() - 1;
    desired_column_ = std::numeric_limits<size_t>::max();
}

void Window::ClampCursor(const Buffer& b) {
    const auto& line = b.GetLineAt(cursor_.row_);
    size_t col = RenderColumnToBufferColumn(line, desired_column_);
    size_t max_col = line.empty() ? 0 : line.size() - 1;
    cursor_.column_ = std::min(col, max_col);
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
    std::size_t max_col = line.empty() ? 0 : line.size() - 1;
    cursor_.column_ = std::min(col, max_col);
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
} // namespace sjtu
