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
    frame.append(contents.substr(0, width));
    frame += "\x1b[K";
    if (newline) {
        frame += "\r\n";
    }
}

std::string CursorSequence(std::size_t row, std::size_t column) {
    //生成定位光标的ANSI转义序列,这里接收的行列都从1开始
    return "\x1b[" + std::to_string(row) + ';' + std::to_string(column) + 'H';
}

}

std::string Renderer::Render(const Buffer& buffer, const Window& window, const RenderState& state) const {
    //1. 隐藏光标并回到屏幕左上角,开始拼接新的一帧(一帧就是一个长string)
    //2. 按视口逐行取Buffer内容,展开Tab后再横向截取;超出文件的行显示~
    //3. 绘制底部一行,优先显示命令行,其次是提示信息,最后是Insert模式标记
    //4. 根据当前模式计算光标的屏幕位置,追加定位序列并重新显示光标
    //你应该区分我们的Cursor光标(它代表当前用户在修改文件的哪个位置)和终端显示的白色亮条,白色亮条在屏幕中的位置是由光标位置和视口位置计算的
    auto& viewport = window.GetViewport();
    auto width = std::max<std::size_t>(viewport.columns_, 1);

    std::string frame;
    frame.reserve((viewport.rows_ + 1) * (width + 8));
    frame += "\x1b[?25l";
    frame += "\x1b[H";
    
    // std::ofstream dbg("mv.txt", std::ios::app);
    for (std::size_t screen_row = 0; screen_row < viewport.rows_; ++screen_row) {
        //这里是提示2中的部分
        std::size_t buffer_now = viewport.top_ + screen_row;
        std::string content;
        if(buffer_now < buffer.GetLineCount()) {
            content = ExpandForDisplay(buffer.GetLineAt(buffer_now), viewport.left_, width);
        } else {
            content = "~";
        }
        // dbg<<content<<"\n";
        AppendClearedLine(frame, content, width, true);
    }  

    std::string bottom;
    std::size_t caret_column = 0;
    if (state.mode_ == Mode::CommandLine) {
        std::string raw = std::string(1, state.search_prompt_) + state.command_;
        std::size_t win = std::max<std::size_t>(2, width);
        std::size_t want = raw.size();
        std::size_t off = (want + 1 > win) ? (want + 1 - win) : 0;
        bottom = raw.substr(off);
        caret_column = want - off;
    } else if (!state.message_.empty()) {
        bottom = state.message_;
    } else if (state.mode_ == Mode::Insert) {
        bottom = "-- INSERT --";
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
    for(char ch : line) {
        std::size_t next_column = NextScreenColumn(cur_column, ch);
        std::size_t lo = std::max(cur_column, left);
        std::size_t hi = std::min(next_column, left + width);
        if(lo < hi) {
            if(ch == '\t') {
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
