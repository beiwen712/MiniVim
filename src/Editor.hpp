/*
Editor.hpp
Editor负责协调各个模块,保存当前模式,并根据输入调用Buffer和Window完成编辑.
你可以沿着Run -> ProcessKey -> 各模式的处理函数阅读程序,再看RefreshScreen如何把结果显示出来.
*/
#ifndef MINIVIM_EDITOR_HPP
#define MINIVIM_EDITOR_HPP

#include <filesystem>
#include <string>
#include <map>

#include "Buffer.hpp"
#include "Command.hpp"
#include "Renderer.hpp"
#include "Terminal.hpp"
#include "Types.hpp"
#include "Window.hpp"


namespace sjtu {

class Editor {

public:
    explicit Editor(const std::filesystem::path& path = {});

    //编辑器的主循环,直到用户要求退出
    void Run();
    bool IsRunning() const noexcept;

private:
    struct InsertState { 
        bool active_{false};
        Position start_;
        size_t count_{1};
        enum class Kind { Normal, LineBelow, LineAbove } kind_{Kind::Normal};
    };
    InsertState insert_state_;
    void ReplayInsert();
    //屏幕刷新,生成新的一帧,在Run循环中第一个调用
    void RefreshScreen();

    //总执行逻辑,根据Key和Mode分发给下属函数来处理
    void ProcessKey(KeyEvent key);

    //ProcessKey的下属函数之一,Editor对NormalMode下的Action的执行,这个action是从parser传进来的
    void Execute(const EditorAction& action);

    //ProcessKey的下属函数之一,Editor在InsertMode下对于KeyEvent的处理逻辑
    //FAQ:为啥InsertMode和CommandMode的处理直接属于Editor.hpp/cpp,而NormalMode则分出去一个单独的文件(Command.hpp/cpp)?
    //NormalMode的命令解析部分比较复杂所以我们单独解析,而这两部分逻辑需要Editor直接统筹全局其他模块且比较简明
    void EnterInsert(Position position, size_t count = 1, InsertState::Kind kind = InsertState::Kind::Normal);
    void LeaveInsert();
    void HandleInsert(KeyEvent key);

    //ProcessKey的下属函数之一,Editor在CommandMode下对于KeyEvent的处理逻辑
    void HandleCommandLine(KeyEvent key);
    void ExecuteCommandLine();
    void LeaveCommandLine();

    bool SaveBuffer(const std::filesystem::path& path = {});

    Buffer buffer_; //文件的实际内容
    Terminal terminal_; //读取按键,向终端输出,管理终端设置
    Window window_; //光标和当前可见区域
    Renderer renderer_; //根据内容和状态生成要输出的画面
    NormalModeParser normal_parser_; //把Normal模式的按键转换成EditorAction

    Mode mode_{Mode::Normal}; //当前编辑模式
    std::string command_; //命令行模式下已经输入的内容,不含开头的冒号
    std::string message_; //底部的提示或错误信息
    bool running_{true}; //设为false后结束主循环

    struct Register{
        std::string content_;
        bool linewise_{false};
    };
    std::map<char, Register> registers_;

    struct SearchState {
        std::string pattern_;
        bool forward_{true}; // '/' = true, '?' = false
        bool valid_{false};
    };
    bool pending_forward_{true};
    bool search_mode_{false};
    SearchState search_;
    std::string search_input_;
    
    bool search_has_count{false};
    std::size_t search_count_{1};
  
    // ==== Undo / Redo ====
    struct UndoEntry {
        std::vector<std::string> lines_;
        Position cursor_;
    };
    std::vector<UndoEntry> undo_stack_;
    std::vector<UndoEntry> redo_stack_;
    std::optional<UndoEntry> pending_undo_;
    int macro_depth_ = 0;
    int playback_depth_ = 0;
    void BeginEdit(Position restore_pos);
    bool CommitEdit();
    void ExecuteUndo(std::size_t count);
    void ExecuteRedo(std::size_t count);

    // ==== U 行快照 ====
    struct LineSnapshot {
        std::size_t row_;
        std::string content_;
        std::size_t col_;
    };
    std::optional<LineSnapshot> line_snapshot_;

    struct VisualState {
        bool active_{false};
        bool line_mode_{false};
        Position start_;
    };
    VisualState visual_;
    void EnterVisual(bool line_mode, size_t count);
    void LeaveVisual();
    void ExecuteVisualOperator(const EditorAction& action);
    void MaybeSnapshotLine(std::size_t row, std::size_t col);
    void ExecuteUndoLine();

    void ExecuteSearch();
    void SearchJump(size_t count, bool forward);

    void ExecuteOperator(const EditorAction& action);
    Position ComputeMotionEnd(const EditorAction& action) const;
    bool MotionIsInclusive(Motion m) const;
    void WriteRegister(char reg, std::string content, bool linewise);

    void ExecutePut(const EditorAction& action);
    void ExecuteDeleteChar(const EditorAction& action, bool backward);
    void ExecuteToggleCase(const EditorAction& action);
    void ExecuteJoinLines(const EditorAction& action);
    void ExecuteInsertLine(const EditorAction& action, bool above);
    void ExecuteInsertAtLine(const EditorAction& action, bool at_end);

    void InsertLineAt(std::size_t row, const std::string& content);
    void EraseLineAt(std::size_t row);
    void SplitLineAt(std::size_t row, std::size_t column);

    void ExecuteReplaceChar(const EditorAction& action);
    void ExecuteIndent(const EditorAction& action, bool right);
    void ExecuteVisualIndent(const EditorAction& action, bool right);
      //MacroPlay
    bool recording_ = false;
    char recording_reg_ = 0;
    std::string recording_keys_;
    char last_recording_reg_ = 0;

    void RecordKey(KeyEvent key);
    void StopRecording();
    void ReplayMacro(char reg, std::size_t count);
    void ReplayLastMacro(std::size_t count);
    static std::vector<KeyEvent> StringToKeys(const std::string& s);

    void HandleVisual(KeyEvent key);
    void ExitVisual();

    bool WriteFileKeepName(const std::filesystem::path& path);
    static bool IsPrefixOf(const std::string& name, const std::string& full);
    void ReloadBuffer(const std::filesystem::path& path);

    struct RepeatRecord {
        bool valid_ = false;
        EditorAction action_;
        std::string insert_text_;
        bool is_visual_ = false;
        bool visual_line_mode_ = false;
        std::size_t visual_len_ = 0;
    };
    RepeatRecord last_repeat_;
    bool pending_insert_active_ = false;
    EditorAction pending_insert_action_;
    std::string pending_insert_text_;

    void BeginInsertRecord(const EditorAction& action);
    void FinishInsertRecord();
    void RecordRepeat(const EditorAction& action);
    void RecordVisualRepeat(const EditorAction& action, const Position& hi, const Position& lo);
    void ExecuteRepeat(std::size_t new_count, bool has_new_count);
};

} // namespace sjtu

#endif // MINIVIM_EDITOR_HPP
