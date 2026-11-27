
#include "Command.hpp"
#include "TestUtil.hpp"

using namespace sjtu;

// 辅助：喂一个普通字符
static EditorAction Feed(NormalModeParser& p, char ch) {
    return p.Feed(KeyEvent::Character(ch));
}

// 辅助：喂 ESC
static EditorAction FeedEsc(NormalModeParser& p) {
    KeyEvent e;
    e.code_ = KeyCode::Escape;
    return p.Feed(e);
}

// ---- 1. Basic 回归 ----
static void TestBasicRegression() {
    NormalModeParser p;
    CHECK(Feed(p, 'i').kind_ == ActionKind::InsertBefore);
    CHECK(Feed(p, 'a').kind_ == ActionKind::InsertAfter);
    CHECK(Feed(p, ':').kind_ == ActionKind::EnterCommandLine);

    auto a = Feed(p, 'h');
    CHECK(a.kind_ == ActionKind::Move);
    CHECK(a.motion_ == Motion::Left);

    a = Feed(p, 'j');
    CHECK(a.motion_ == Motion::Down);
    a = Feed(p, 'k');
    CHECK(a.motion_ == Motion::Up);
    a = Feed(p, 'l');
    CHECK(a.motion_ == Motion::Right);
}

// ---- 2. 单步 motion ----
static void TestMotion() {
    NormalModeParser p;

    auto a = Feed(p, 'w');
    CHECK(a.kind_ == ActionKind::Move);
    CHECK(a.motion_ == Motion::WordForward);
    CHECK_SIZE(a.count_, 1u);

    a = Feed(p, '$');
    CHECK(a.motion_ == Motion::LineEnd);

    a = Feed(p, '0');
    CHECK(a.motion_ == Motion::LineStart);

    a = Feed(p, '^');
    CHECK(a.motion_ == Motion::LineFirstNonBlank);

    a = Feed(p, 'e');
    CHECK(a.motion_ == Motion::WordEnd);

    a = Feed(p, 'b');
    CHECK(a.motion_ == Motion::WordBackward);

    a = Feed(p, 'G');
    CHECK(a.motion_ == Motion::FileEnd);
    CHECK(a.linewise_);      // G 是 linewise
}

// ---- 3. count 累积 ----
static void TestCount() {
    NormalModeParser p;

    // 2w
    Feed(p, '2');
    auto a = Feed(p, 'w');
    CHECK(a.motion_ == Motion::WordForward);
    CHECK_SIZE(a.count_, 2u);

    // 12j
    Feed(p, '1');
    Feed(p, '2');
    a = Feed(p, 'j');
    CHECK(a.motion_ == Motion::Down);
    CHECK_SIZE(a.count_, 12u);

    // 0 单独：LineStart
    a = Feed(p, '0');
    CHECK(a.motion_ == Motion::LineStart);
    CHECK_SIZE(a.count_, 1u);

    // 3 后跟 0：count 30
    Feed(p, '3');
    Feed(p, '0');
    a = Feed(p, 'j');
    CHECK_SIZE(a.count_, 30u);
}

// ---- 4. 操作符 + motion ----
static void TestOperatorMotion() {
    NormalModeParser p;

    // d 挂起
    auto a = Feed(p, 'd');
    CHECK(a.kind_ == ActionKind::None);

    // dw
    a = Feed(p, 'w');
    CHECK(a.kind_ == ActionKind::Delete);
    CHECK(a.motion_ == Motion::WordForward);
    CHECK(!a.linewise_);

    // d$：linewise 为 false（$ 是 charwise inclusive）
    Feed(p, 'd');
    a = Feed(p, '$');
    CHECK(a.kind_ == ActionKind::Delete);
    CHECK(a.motion_ == Motion::LineEnd);
    CHECK(!a.linewise_);

    // dj：linewise
    Feed(p, 'd');
    a = Feed(p, 'j');
    CHECK(a.kind_ == ActionKind::Delete);
    CHECK(a.linewise_);
}

// ---- 5. 操作符重复（dd/cc/yy）----
static void TestOperatorRepeat() {
    NormalModeParser p;

    // dd
    Feed(p, 'd');
    auto a = Feed(p, 'd');
    CHECK(a.kind_ == ActionKind::Delete);
    CHECK(a.linewise_);
    CHECK(!a.motion_.has_value());

    // cc
    Feed(p, 'c');
    a = Feed(p, 'c');
    CHECK(a.kind_ == ActionKind::Change);
    CHECK(a.linewise_);

    // yy
    Feed(p, 'y');
    a = Feed(p, 'y');
    CHECK(a.kind_ == ActionKind::Yank);
    CHECK(a.linewise_);
}

// ---- 6. 操作符后跟 count ----
static void TestOperatorCount() {
    NormalModeParser p;

    // d2w
    Feed(p, 'd');
    Feed(p, '2');
    auto a = Feed(p, 'w');
    CHECK(a.kind_ == ActionKind::Delete);
    CHECK_SIZE(a.count_, 2u);
    CHECK(a.motion_ == Motion::WordForward);

    // c3e
    Feed(p, 'c');
    Feed(p, '3');
    a = Feed(p, 'e');
    CHECK(a.kind_ == ActionKind::Change);
    CHECK_SIZE(a.count_, 3u);
    CHECK(a.motion_ == Motion::WordEnd);
}

// ---- 7. g 前缀 ----
static void TestGPrefix() {
    NormalModeParser p;

    // gg
    Feed(p, 'g');
    auto a = Feed(p, 'g');
    CHECK(a.kind_ == ActionKind::Move);
    CHECK(a.motion_ == Motion::FileStart);

    // ge
    Feed(p, 'g');
    a = Feed(p, 'e');
    CHECK(a.motion_ == Motion::WordEndBackward);

    // gE
    Feed(p, 'g');
    a = Feed(p, 'E');
    CHECK(a.motion_ == Motion::BigWordEndBackward);

    // g + 非法字符：取消
    Feed(p, 'g');
    a = Feed(p, 'x');
    CHECK(a.kind_ == ActionKind::None);
}

// ---- 8. 寄存器前缀 ----
static void TestRegister() {
    NormalModeParser p;

    // "ayy
    Feed(p, '"');
    Feed(p, 'a');
    auto a = Feed(p, 'y');
    CHECK(a.kind_ == ActionKind::None);   // 挂起

    a = Feed(p, 'y');
    CHECK(a.kind_ == ActionKind::Yank);
    CHECK(a.reg_ == 'a');
    CHECK(a.linewise_);

    // "bdw
    Feed(p, '"');
    Feed(p, 'b');
    Feed(p, 'd');
    a = Feed(p, 'w');
    CHECK(a.kind_ == ActionKind::Delete);
    CHECK(a.reg_ == 'b');
    CHECK(a.motion_ == Motion::WordForward);
}

// ---- 9. r 前缀 ----
static void TestReplace() {
    NormalModeParser p;

    auto a = Feed(p, 'r');
    CHECK(a.kind_ == ActionKind::None);   // 挂起

    a = Feed(p, 'x');
    CHECK(a.kind_ == ActionKind::ReplaceChar);
    CHECK(a.ch_ == 'x');

    // 3rx：count 带过来
    Feed(p, '3');
    Feed(p, 'r');
    a = Feed(p, 'z');
    CHECK(a.kind_ == ActionKind::ReplaceChar);
    CHECK(a.ch_ == 'z');
    CHECK_SIZE(a.count_, 3u);
}

// ---- 10. ESC 清空状态 ----
static void TestEscapeResets() {
    NormalModeParser p;

    // 2d + ESC + w：应该变成普通 w，count=1，不是 Delete
    Feed(p, '2');
    Feed(p, 'd');
    FeedEsc(p);
    auto a = Feed(p, 'w');
    CHECK(a.kind_ == ActionKind::Move);
    CHECK(a.motion_ == Motion::WordForward);
    CHECK_SIZE(a.count_, 1u);

    // "a + ESC + y：reg 应被清空
    Feed(p, '"');
    Feed(p, 'a');
    FeedEsc(p);
    Feed(p, 'y');
    a = Feed(p, 'y');
    CHECK(a.kind_ == ActionKind::Yank);
    CHECK(a.reg_ == 0);
}

// ---- 11. 非法序列取消 ----
static void TestInvalidSequence() {
    NormalModeParser p;

    // d 后跟非 motion 字符：取消，返回 None
    Feed(p, 'd');
    auto a = Feed(p, 'i');
    CHECK(a.kind_ == ActionKind::None);

    // 之后的 w 应该是普通 motion
    a = Feed(p, 'w');
    CHECK(a.kind_ == ActionKind::Move);
    CHECK(a.motion_ == Motion::WordForward);
}

// ---- 12. 方向键 ----
static void TestArrowKeys() {
    NormalModeParser p;

    KeyEvent left;
    left.code_ = KeyCode::ArrowLeft;
    auto a = p.Feed(left);
    CHECK(a.kind_ == ActionKind::Move);
    CHECK(a.motion_ == Motion::Left);

    KeyEvent down;
    down.code_ = KeyCode::ArrowDown;
    a = p.Feed(down);
    CHECK(a.motion_ == Motion::Down);
}

static void RunAll() {
    TestBasicRegression();
    TestMotion();
    TestCount();
    TestOperatorMotion();
    TestOperatorRepeat();
    TestOperatorCount();
    TestGPrefix();
    TestRegister();
    TestReplace();
    TestEscapeResets();
    TestInvalidSequence();
    TestArrowKeys();
}

// TEST_MAIN()