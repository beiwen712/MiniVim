/*
Window.hpp
Window保存光标位置和正文的可见区域,根据Buffer的行数和行长限制移动范围.
移动只改变光标和视口,文件内容的修改由Buffer完成.
*/
#ifndef MINIVIM_WINDOW_HPP
#define MINIVIM_WINDOW_HPP

#include "Buffer.hpp"
#include "Types.hpp"
#include <map>
#include <optional>

namespace sjtu {

class Window {

public:
    void Resize(ScreenSize terminal_size);

    void ApplyMotion(const Buffer& buffer, Motion motion);
    void ApplyMotion(const Buffer& buffer, Motion motion, std::size_t count, bool has_count); //Advanced

    void EnsureCursorVisible(const Buffer& buffer);

    //allow_line_end为true时允许停在最后一个字符之后,供插入模式使用
    void SetCursor(const Buffer& buffer, Position position, bool allow_line_end);
    const Position& GetCursor() const ;
    const Viewport& GetViewport() const ;

    void SetMark(char name);
    std::optional<Position> GetMark(char name) const;
    void NotifyLinesInserted(std::size_t row, std::size_t count);
    void NotifyLinesDeleted(std::size_t row, std::size_t count);
    void NotifyLineSplit(std::size_t row, std::size_t column);
    void NotifyLineJoined(std::size_t row, std::size_t row_len, bool added_space, bool next_empty);

    struct TextRange { Position start_, end_; };
    TextRange GetTextObjectRange(const Buffer &b, Motion m, size_t count, char quote = '"');
    void SetVisual(bool v) { visual_cursor_ = v; }

    void ScrollToTop(const Buffer& buffer);
    void ScrollToCenter(const Buffer& buffer);
    void ScrollToBottom(const Buffer& buffer);
    void ScrollByLines(const Buffer& buffer, long long delta);
    void ScrollHalfScreen(const Buffer& buffer, bool down, size_t count, bool has_explicit_count);

private:
    void MoveLeft(const Buffer& buffer, size_t count);
    void MoveRight(const Buffer& buffer, size_t count);
    void MoveUp(const Buffer& buffer, size_t count);
    void MoveDown(const Buffer& buffer, size_t count);
    //Advanced
    void MoveWordForward(const Buffer& buffer, std::size_t count, bool big);
    void MoveWordEnd(const Buffer& buffer, std::size_t count, bool big);
    void MoveWordBackward(const Buffer& buffer, std::size_t count, bool big);
    void MoveWordEndBackward(const Buffer& buffer, std::size_t count, bool big);
    void MoveLineStart(const Buffer& buffer);
    void MoveFirstNonBlank(const Buffer& buffer);
    void MoveLineEnd(const Buffer& buffer);
    void MoveFileStart(const Buffer& buffer, size_t count, bool has_count);
    void MoveFileEnd(const Buffer& buffer, size_t count, bool has_count);
    void MoveMatchingBracket(const Buffer& buffer);
    void MovePercent(const Buffer& buffer, size_t count);
    void ClampCursor(const Buffer& buffer); // 光标夹到合法列

    void ResetDesiredColumn(const Buffer& buffer);

    void MoveToLineKeepVisualColumn(const Buffer& buffer, std::size_t row);

    size_t CursorRenderColumn(const Buffer& b) const;
    Position cursor_{}; //Buffer中的光标位置
    Viewport viewport_{}; //正文可见区域及其滚动偏移
    size_t desired_column_{0}; //上下移动时希望保持的显示列,经过短行时也保留这个目标
    bool caret_after_text = false;
    std::map<char, Position> marks_; //维护标记

    bool visual_cursor_{false};
    TextRange WordObj(const Buffer& b, size_t count, bool big, bool inner);
    TextRange BlockObj(const Buffer& b, size_t count, char open, char close, bool inner);
    TextRange ParaObj(const Buffer& b, size_t count, bool inner);
    TextRange QuoteObj(const Buffer& b, size_t count, bool inner, char quote);
    static size_t RunEnd(const std::string& ln, size_t p, bool big);
};

} // namespace sjtu

#endif // MINIVIM_WINDOW_HPP
