#include "Renderer.hpp"
#include "TextLayout.hpp"
#include <assert.h>
//
// #include <fstream>
namespace sjtu {

//我们在Render中保留了所有需要用到控制序列的部分逻辑,你不应该修改它们.
//啥是控制序列?它们是嵌入在文本流中的“指令”,告诉终端执行特定操作(比如移动光标、改变文字颜色、清屏或清除行内容).   
namespace {

void AppendClearedLine(std::string& frame, std::string_view contents, std::size_t width, bool newline) {
    //追加不超过width列的显示内容,再用ESC[K清除这一行余下的旧内容
    //需要换行时同时输出回车和换行,因为raw模式关闭了终端的自动输出转换
    //你在生成帧的时候生成每一行都应该调用这个函数
    frame += "\x1b[K";
    std::size_t visible = 0;
    std::size_t i = 0;
    while(i < contents.size() && visible < width) {
        if(contents[i] == '\x1b' && i + 1 < contents.size() && contents[i + 1] == '[') {
            std::size_t j = i + 2;
            while(j < contents.size() && !std::isalpha(static_cast<unsigned char>(contents[j])) && contents[j] != 'm') ++j;
            if(j < contents.size()) ++j;
            frame.append(contents.substr(i, j - i));
            i = j;
        } else {
            frame.push_back(contents[i]);
            ++visible;
            ++i;
        }
        
    }
    
    
    if (newline) {
        frame += "\r\n";
    }
}

std::string CursorSequence(std::size_t row, std::size_t column) {
    //生成定位光标的ANSI转义序列,这里接收的行列都从1开始
    return "\x1b[" + std::to_string(row) + ';' + std::to_string(column) + 'H';
}

}   
#define ANSI_HL_ON  "\x1b[38;2;0;0;0;48;2;240;240;240m"
#define ANSI_HL_OFF "\x1b[39;49m"
std::string Renderer::Render(const Buffer& buffer, const Window& window, const RenderState& state) const {
    //1. 隐藏光标并回到屏幕左上角,开始拼接新的一帧(一帧就是一个长string)
    //2. 按视口逐行取Buffer内容,展开Tab后再横向截取;超出文件的行显示~
    //3. 绘制底部一行,优先显示命令行,其次是提示信息,最后是Insert模式标记
    //4. 根据当前模式计算光标的屏幕位置,追加定位序列并重新显示光标
    //你应该区分我们的Cursor光标(它代表当前用户在修改文件的哪个位置)和终端显示的白色亮条,白色亮条在屏幕中的位置是由光标位置和视口位置计算的
    auto& viewport = window.GetViewport();
    auto width = std::max<std::size_t>(viewport.columns_, 1);
    
    Position sel_lo = state.visual_start_, sel_hi = state.visual_end_;
    if(sel_lo.row_ > sel_hi.row_ || (sel_lo.row_ == sel_hi.row_ && sel_lo.column_ > sel_hi.column_)) {
        std::swap(sel_lo, sel_hi);
    }

    std::string frame;
    frame.reserve((viewport.rows_ + 1) * (width + 8));
    frame += "\x1b[?25l";
    frame += "\x1b[H";

    for (std::size_t screen_row = 0; screen_row < viewport.rows_; ++screen_row) {
        //这里是提示2中的部分
        std::size_t buffer_now = viewport.top_ + screen_row;
        std::string content;
        if(buffer_now < buffer.GetLineCount()) {
            content.reserve(width);
            std::size_t cur_column = 0;
            std::string line = buffer.GetLineAt(buffer_now);
            bool in_hl = false;
            for(std::size_t col_idx = 0; col_idx < line.size(); ++col_idx) {
                char ch = line[col_idx];
                std::size_t next_column = NextScreenColumn(cur_column, ch);
                std::size_t lo = std::max(cur_column, viewport.left_);
                std::size_t hi = std::min(next_column, viewport.left_ + width);
                bool selected = false;
                if(state.visual_active_) {
                    if(state.visual_line_mode_) {
                        selected = (buffer_now >= sel_lo.row_ && buffer_now <= sel_hi.row_);
                    } else {
                        Position pos{buffer_now, col_idx};
                        bool after_lo = (pos.row_ > sel_lo.row_) || 
                                        (pos.row_ == sel_lo.row_ && pos.column_ >= sel_lo.column_);
                        bool before_hi = (pos.row_ < sel_hi.row_) ||
                                        (pos.row_ == sel_hi.row_ && pos.column_ <= sel_hi.column_);
                        selected = after_lo && before_hi;
                    }   
                } 
                if(lo < hi) {
                    if(selected && !in_hl) { content += ANSI_HL_ON; in_hl = true; }
                    else if(!selected && in_hl) { content += "\x1b[0m"; in_hl = false; }
                    if(ch == '\t') {
                        // assert(0);
                        content.append(hi - lo, ' ');
                    } else {
                        content.push_back(ch);
                    }
                }
                cur_column = next_column;
                if(cur_column >= viewport.left_ + width) break;
            }
            if(in_hl) content += "\x1b[0m";
            if(state.visual_active_ && !state.visual_line_mode_) {
                bool eol_sel = (buffer_now >= sel_lo.row_ && buffer_now < sel_hi.row_)
                            || (buffer_now == sel_hi.row_ && sel_hi.column_ >= line.size());
                if(eol_sel && cur_column >= viewport.left_ && (cur_column - viewport.left_) < width)
                    content += ANSI_HL_ON " " ANSI_HL_OFF;
            }
            // content = ExpandForDisplay(buffer.GetLineAt(buffer_now), viewport.left_, width);
        } else {
            content = "~";
        }
        AppendClearedLine(frame, content, width, true);
    }  

    std::string bottom;
    if (state.mode_ == Mode::CommandLine) {
        bottom = std::string(1, state.search_prompt_) + state.command_;
    } else if (!state.message_.empty()) {
        bottom = state.message_;
    } else if (state.mode_ == Mode::Insert) {
        bottom = "-- INSERT --";
    } else if (state.mode_ == Mode::Visual) {
        bottom = "-- VISUAL --";
    }
    bottom = ExpandForDisplay(bottom, 0, width);
    AppendClearedLine(frame, bottom, width, false);
    //这里是提示3中的部分
    //我们只会在CommandMode的时候检查一下底部的命令内容,在NormalMode不会看底部,所以message你可以随意写

    std::size_t cursor_row{0};
    std::size_t cursor_column{0};
    if(state.mode_ == Mode::CommandLine) {
        cursor_row = viewport.rows_;
        cursor_column = 1 + state.command_.size();
    } else {
        Position cursor = window.GetCursor();
        cursor_row = (cursor.row_ >= viewport.top_) ? cursor.row_ - viewport.top_ : 0;
        //计算cursor_row和cursor_column即可    
        if(cursor.row_ < buffer.GetLineCount()) {
            const std::string &line = buffer.GetLineAt(cursor.row_);
            std::size_t display_column = state.mode_ == Mode::Normal ? BufferColumnToCursorColumn(line, cursor.column_) : BufferColumnToRenderColumn(line, cursor.column_);
            cursor_column = (display_column >= viewport.left_) ? display_column - viewport.left_ : 0;  
        }
    }
    

    frame += CursorSequence(cursor_row + 1, cursor_column + 1);
    frame += "\x1b[?25h";
    return frame;
}

std::string Renderer::ExpandForDisplay(std::string_view line, std::size_t left, std::size_t width) {
    //从左到右扫描buffer中一整行的实际内容,并扩展到render应该输出的视图
    //你应该在Render中调用这个函数,并把函数返回的结果按照视口剪切用于Render的某些行

    std::string content;
    content.reserve(width);
    std::size_t cur_column = 0;
    for(std::size_t col_idx = 0; col_idx < line.size(); ++col_idx) {
        char ch = line[col_idx];
        std::size_t next_column = NextScreenColumn(cur_column, ch);
        std::size_t lo = std::max(cur_column, left);
        std::size_t hi = std::min(next_column, left + width);
        if(lo < hi) {
            if(ch == '\t') {
                // assert(0);
                content.append(hi - lo, ' ');
            } else {
                content.push_back(ch);
            }
        }
        cur_column = next_column;
        if(cur_column >= left + width) break;
    }
    return content;
}
} // namespace sjtu
