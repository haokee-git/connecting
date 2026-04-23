#include "raylib.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
using WinBool = int;
using WinDword = unsigned long;

constexpr WinDword kAttachParentProcess = static_cast<WinDword>(-1);
constexpr WinDword kCodePageUtf8 = 65001;

extern "C" {
__declspec(dllimport) WinBool __stdcall AllocConsole();
__declspec(dllimport) WinBool __stdcall AttachConsole(WinDword processId);
__declspec(dllimport) WinBool __stdcall SetConsoleCP(WinDword codePageId);
__declspec(dllimport) WinBool __stdcall SetConsoleOutputCP(WinDword codePageId);
}
#endif

namespace {

constexpr int kScreenWidth = 1280;
constexpr int kScreenHeight = 800;
constexpr float kLineThickness = 14.0f;
constexpr float kNodeRadius = 24.0f;
constexpr float kSampleDistance = 5.0f;
constexpr float kBaseBoardWidth = 855.2f;
constexpr float kBaseBoardHeight = 672.0f;
constexpr int kTotalLevels = 100;
constexpr int kMaxPairCount = 20;

const char* kGlyphBank = R"(
ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789
.,:;!?+-*/=<>()[]{}#%&_'"/\|@ 
清芽连线 软糖连线 开始游戏 关卡选择 新手教程 设置 退出 菜单 返回
第关 初芽 晨露 河湾 叶影 微风 花径 海盐 山茶 雨后 星桥 难度 配对
竹影 松风 溪声 云岫 月白 清辉 柳岸 荷衣 兰舟 雁回 听泉 浅汀 霜叶 晚晴 星浦 雾林 云栖 竹露 松径 花信
青岚 素月 明溪 碧涧 南枝 北渚 春酿 夏弦 秋水 冬晴 烟萝 石泉 云锦 露华 桂影 梅雪 芦花 潮生 岛歌 沙汀
晴川 暮雪 微澜 归帆 远岫 星潮 月渡 风荷 竹篱 松窗 云阶 雨篱 花坞 茶烟 书灯 墨池 琴台 画桥 诗径 香雪
清砚 碧梧 银汉 玉露 金风 流萤 镜湖 苍苔 白石 翠微 遥岑 暖烟 寒汀 晓渡 夕照 澄江 云帆 月痕 星槎 雪径
春山 秋浦 烟波 水云 林霁 岚光 溪月 松月 鹤梦 清梦
计时 最佳 星级 未完成 已完成 下一关 重玩 重新开始 首页 教程
按住同色起点 拖到同色终点 路线可以自由弯曲 不能碰到边框 也不能与已有路线交叉
如果碰边或交叉 这条线会马上断开 右键点击已连接的线 可以删除并重画
越快完成 星级越高 准备好后从第一关开始吧 鼠标左键长按拖动
当前关卡 用时 目标 三星 二星 动画强度 色盲辅助符号 全屏 清空成绩
开启 关闭 较慢 标准 灵动 保存成功 已删除一条线 碰到边框 线交叉 断开了
松开在同色点上完成连接 所有关卡 阶段进度 素材 字体 背景
自由画线，把同色小点轻轻牵在一起。
左键长按一个点，拖到同色的另一个点后松开。
路线可以弯成任何形状；碰到边框或已有线就会断开。
右键点击已连接的线可以删除，完成越快星级越高。
按住同色点开始连线 上一页 完成！ 成绩已清空 不配备声音，专注安静解谜。
，。；！
)";

#ifdef _WIN32
bool WantsConsole(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i] ? argv[i] : "";
    if (arg == "--console" || arg == "--debug-console" || arg == "-console" || arg == "/console") {
      return true;
    }
  }
  return false;
}

void EnableOptionalConsole(int argc, char** argv) {
  if (!WantsConsole(argc, argv)) return;

  if (!AttachConsole(kAttachParentProcess)) {
    AllocConsole();
  }

  SetConsoleCP(kCodePageUtf8);
  SetConsoleOutputCP(kCodePageUtf8);

  FILE* stream = std::freopen("CONIN$", "r", stdin);
  (void)stream;
  stream = std::freopen("CONOUT$", "w", stdout);
  (void)stream;
  stream = std::freopen("CONOUT$", "w", stderr);
  (void)stream;
}
#else
void EnableOptionalConsole(int, char**) {}
#endif

Color Hex(unsigned int rgb, unsigned char alpha = 255) {
  return {
      static_cast<unsigned char>((rgb >> 16) & 0xff),
      static_cast<unsigned char>((rgb >> 8) & 0xff),
      static_cast<unsigned char>(rgb & 0xff),
      alpha,
  };
}

float Clamp01(float value) {
  return std::max(0.0f, std::min(1.0f, value));
}

float EaseOutCubic(float t) {
  t = Clamp01(t);
  float inv = 1.0f - t;
  return 1.0f - inv * inv * inv;
}

float EaseOutBack(float t) {
  t = Clamp01(t);
  constexpr float c1 = 1.70158f;
  constexpr float c3 = c1 + 1.0f;
  return 1.0f + c3 * std::pow(t - 1.0f, 3.0f) + c1 * std::pow(t - 1.0f, 2.0f);
}

Rectangle Inset(Rectangle rect, float inset) {
  return {rect.x + inset, rect.y + inset, rect.width - inset * 2.0f, rect.height - inset * 2.0f};
}

Rectangle ScaleFromCenter(Rectangle rect, float scale) {
  Vector2 center = {rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f};
  float width = rect.width * scale;
  float height = rect.height * scale;
  return {center.x - width * 0.5f, center.y - height * 0.5f, width, height};
}

float Roundness(Rectangle rect, float radius) {
  return std::min(1.0f, (radius * 2.0f) / std::max(1.0f, std::min(rect.width, rect.height)));
}

float Distance(Vector2 a, Vector2 b) {
  return Vector2Distance(a, b);
}

Vector2 Lerp(Vector2 a, Vector2 b, float t) {
  return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

float Cross(Vector2 a, Vector2 b, Vector2 c) {
  return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

bool SamePoint(Vector2 a, Vector2 b, float eps = 0.5f) {
  return Distance(a, b) <= eps;
}

bool OnSegment(Vector2 a, Vector2 b, Vector2 p) {
  constexpr float eps = 0.001f;
  if (std::fabs(Cross(a, b, p)) > eps) return false;
  return p.x >= std::min(a.x, b.x) - eps && p.x <= std::max(a.x, b.x) + eps &&
         p.y >= std::min(a.y, b.y) - eps && p.y <= std::max(a.y, b.y) + eps;
}

bool SegmentsIntersect(Vector2 a, Vector2 b, Vector2 c, Vector2 d) {
  if (SamePoint(a, b) || SamePoint(c, d)) return false;

  float c1 = Cross(a, b, c);
  float c2 = Cross(a, b, d);
  float c3 = Cross(c, d, a);
  float c4 = Cross(c, d, b);
  constexpr float eps = 0.001f;

  if (((c1 > eps && c2 < -eps) || (c1 < -eps && c2 > eps)) &&
      ((c3 > eps && c4 < -eps) || (c3 < -eps && c4 > eps))) {
    return true;
  }

  if (std::fabs(c1) <= eps && OnSegment(a, b, c)) return true;
  if (std::fabs(c2) <= eps && OnSegment(a, b, d)) return true;
  if (std::fabs(c3) <= eps && OnSegment(c, d, a)) return true;
  if (std::fabs(c4) <= eps && OnSegment(c, d, b)) return true;

  return false;
}

float DistancePointToSegment(Vector2 p, Vector2 a, Vector2 b) {
  Vector2 ab = Vector2Subtract(b, a);
  float lengthSq = Vector2LengthSqr(ab);
  if (lengthSq < 0.0001f) return Distance(p, a);
  float t = Vector2DotProduct(Vector2Subtract(p, a), ab) / lengthSq;
  t = Clamp01(t);
  return Distance(p, Lerp(a, b, t));
}

float PathLength(const std::vector<Vector2>& path) {
  float total = 0.0f;
  for (size_t i = 1; i < path.size(); ++i) {
    total += Distance(path[i - 1], path[i]);
  }
  return total;
}

std::string FormatTime(float seconds) {
  int total = static_cast<int>(std::floor(seconds + 0.5f));
  int minutes = total / 60;
  int secs = total % 60;
  char buffer[32] = {};
  if (minutes > 0) {
    std::snprintf(buffer, sizeof(buffer), "%d:%02d", minutes, secs);
  } else {
    std::snprintf(buffer, sizeof(buffer), "%ds", secs);
  }
  return buffer;
}

enum class Screen {
  Menu,
  LevelSelect,
  Tutorial,
  Settings,
  Game,
  Complete,
};

enum class Icon {
  None,
  Play,
  Grid,
  Gear,
  Book,
  Back,
  Reset,
  Home,
  Next,
  Trash,
  Plus,
  Minus,
};

struct PairDef {
  Vector2 a;
  Vector2 b;
  Color color;
  std::string symbol;
};

struct Level {
  int number = 1;
  std::string name;
  float threeStarTime = 20.0f;
  float twoStarTime = 35.0f;
  std::vector<PairDef> pairs;
};

struct Connection {
  int pairIndex = -1;
  int fromEndpoint = 0;
  std::vector<Vector2> path;
  float createdAt = 0.0f;
};

struct ActivePath {
  bool active = false;
  bool drawing = false;
  int pairIndex = -1;
  int fromEndpoint = 0;
  float holdTime = 0.0f;
  std::vector<Vector2> path;
};

struct Progress {
  std::vector<float> bestTimes;
  std::vector<int> bestStars;
  int unlocked = 1;
  bool showSymbols = true;
  float animationStrength = 1.0f;
  bool fullscreen = false;
};

std::vector<Color> PairColors() {
  return {
      Hex(0xf36f7b),
      Hex(0x45b99a),
      Hex(0x4b9ee8),
      Hex(0xf1b94f),
      Hex(0xa58af6),
      Hex(0xff8fbd),
      Hex(0x58c8d5),
      Hex(0x8bc35e),
      Hex(0xef8654),
      Hex(0x7f72e5),
      Hex(0xd46ac8),
      Hex(0x2fb8a6),
  };
}

float Hash01(int seed, int salt) {
  float value = std::sin(static_cast<float>(seed * 127 + salt * 311) * 12.9898f) * 43758.5453f;
  return value - std::floor(value);
}

int GcdInt(int a, int b) {
  while (b != 0) {
    int r = a % b;
    a = b;
    b = r;
  }
  return std::abs(a);
}

int CoprimeStep(int count, int seed) {
  const int candidates[] = {7, 5, 3, 1};
  int start = seed % 4;
  for (int i = 0; i < 4; ++i) {
    int step = candidates[(start + i) % 4];
    if (step < count && GcdInt(step, count) == 1) return step;
  }
  return 1;
}

bool HasUsablePointSpread(const Level& level) {
  std::vector<Vector2> points;
  points.reserve(level.pairs.size() * 2);
  for (const PairDef& pair : level.pairs) {
    if (pair.a.x < 0.08f || pair.a.x > 0.92f || pair.a.y < 0.08f || pair.a.y > 0.92f ||
        pair.b.x < 0.08f || pair.b.x > 0.92f || pair.b.y < 0.08f || pair.b.y > 0.92f) {
      return false;
    }
    points.push_back(pair.a);
    points.push_back(pair.b);
  }
  for (size_t i = 0; i < points.size(); ++i) {
    for (size_t j = i + 1; j < points.size(); ++j) {
      if (Vector2Distance(points[i], points[j]) < 0.070f) {
        return false;
      }
    }
  }
  return true;
}

std::vector<Level> MakeLevels() {
  std::vector<Color> c = PairColors();
  const std::vector<std::string> names = {
      "初芽", "晨露", "河湾", "叶影", "微风",
      "花径", "海盐", "山茶", "雨后", "星桥",
      "竹影", "松风", "溪声", "云岫", "月白",
      "清辉", "柳岸", "荷衣", "兰舟", "雁回",
      "听泉", "浅汀", "霜叶", "晚晴", "星浦",
      "雾林", "云栖", "竹露", "松径", "花信",
      "青岚", "素月", "明溪", "碧涧", "南枝",
      "北渚", "春酿", "夏弦", "秋水", "冬晴",
      "烟萝", "石泉", "云锦", "露华", "桂影",
      "梅雪", "芦花", "潮生", "岛歌", "沙汀",
      "晴川", "暮雪", "微澜", "归帆", "远岫",
      "星潮", "月渡", "风荷", "竹篱", "松窗",
      "云阶", "雨篱", "花坞", "茶烟", "书灯",
      "墨池", "琴台", "画桥", "诗径", "香雪",
      "清砚", "碧梧", "银汉", "玉露", "金风",
      "流萤", "镜湖", "苍苔", "白石", "翠微",
      "遥岑", "暖烟", "寒汀", "晓渡", "夕照",
      "澄江", "云帆", "月痕", "星槎", "雪径",
      "春山", "秋浦", "烟波", "水云", "林霁",
      "岚光", "溪月", "松月", "鹤梦", "清梦",
  };

  std::vector<Level> levels;
  levels.reserve(kTotalLevels);

  for (int number = 1; number <= kTotalLevels; ++number) {
    int pairCount = std::min(kMaxPairCount, 2 + (number - 1) / 5);
    float stage = static_cast<float>(number - 1) / static_cast<float>(kTotalLevels - 1);

    Level level;
    level.number = number;
    level.name = names[(number - 1) % names.size()];
    level.threeStarTime = 8.0f + static_cast<float>(number) * 1.35f + static_cast<float>(pairCount) * 3.3f;
    level.twoStarTime = level.threeStarTime * 1.68f + static_cast<float>(pairCount) * 1.9f;
    level.pairs.reserve(pairCount);

    struct Candidate {
      Vector2 point;
      float key;
    };
    std::vector<Candidate> candidates;
    int columns = 5 + std::min(3, number / 25);
    int rows = 5 + std::min(3, (number + 10) / 25);
    float xStep = 0.76f / static_cast<float>(columns - 1);
    float yStep = 0.76f / static_cast<float>(rows - 1);
    float jitter = std::min(xStep, yStep) * (0.08f + stage * 0.09f);

    for (int y = 0; y < rows; ++y) {
      for (int x = 0; x < columns; ++x) {
        int salt = y * 17 + x * 31;
        float px = 0.12f + static_cast<float>(x) * xStep + (Hash01(number, salt) - 0.5f) * jitter;
        float py = 0.12f + static_cast<float>(y) * yStep + (Hash01(number, salt + 97) - 0.5f) * jitter;
        candidates.push_back({{px, py}, Hash01(number, salt + 211)});
      }
    }

    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
      return a.key < b.key;
    });

    std::vector<Vector2> selected;
    selected.reserve(pairCount * 2);
    for (int i = 0; i < pairCount * 2 && i < static_cast<int>(candidates.size()); ++i) {
      selected.push_back(candidates[i].point);
    }

    std::sort(selected.begin(), selected.end(), [](Vector2 a, Vector2 b) {
      float angleA = std::atan2(a.y - 0.5f, a.x - 0.5f);
      float angleB = std::atan2(b.y - 0.5f, b.x - 0.5f);
      if (std::fabs(angleA - angleB) > 0.0001f) return angleA < angleB;
      return Vector2Distance(a, {0.5f, 0.5f}) < Vector2Distance(b, {0.5f, 0.5f});
    });

    if (!selected.empty()) {
      int shift = number % static_cast<int>(selected.size());
      std::rotate(selected.begin(), selected.begin() + shift, selected.end());
    }

    int step = CoprimeStep(pairCount, number);
    int offset = (number / 9) % pairCount;
    // Pair opposite angular ranks through a coprime permutation: straight chords cross heavily, so curves matter.
    for (int i = 0; i < pairCount; ++i) {
      Vector2 a = selected[i];
      Vector2 b = selected[pairCount + ((i * step + offset) % pairCount)];
      level.pairs.push_back({a, b, c[(i + number - 1) % c.size()], std::to_string(i + 1)});
    }

    if (!HasUsablePointSpread(level)) {
      level.pairs.clear();
      for (int i = 0; i < pairCount; ++i) {
        float angle = (static_cast<float>(i) / static_cast<float>(pairCount)) * PI * 2.0f;
        Vector2 a = {0.5f + std::cos(angle) * 0.36f, 0.5f + std::sin(angle) * 0.36f};
        Vector2 b = {0.5f + std::cos(angle + PI + stage * 0.4f) * 0.25f,
                     0.5f + std::sin(angle + PI + stage * 0.4f) * 0.25f};
        level.pairs.push_back({a, b, c[(i + number - 1) % c.size()], std::to_string(i + 1)});
      }
    }

    levels.push_back(std::move(level));
  }

  return levels;
}

class App {
 public:
  App() = default;
  void Run();

 private:
  void Load();
  void Unload();
  void Update(float dt);
  void Draw();

  void UpdateLayout();
  void LoadProgress();
  void SaveProgress();
  void ResetProgress();
  void StartLevel(int index);
  void FinishLevel();
  int StarsFor(float seconds, const Level& level) const;

  void UpdateGame(float dt);
  void StartActivePath(int pairIndex, int endpoint);
  void CancelActivePath(const std::string& message, Vector2 where);
  void TryCompleteActivePath();
  bool ValidateNewSegment(Vector2 from, Vector2 to, std::string* reason) const;
  bool SegmentHitsConnections(Vector2 from, Vector2 to) const;
  bool SegmentHitsActivePath(Vector2 from, Vector2 to) const;
  int FindConnection(int pairIndex) const;
  void RemoveConnection(int connectionIndex);
  bool FindNodeAt(Vector2 mouse, int* pairIndex, int* endpoint) const;
  bool FindLineAt(Vector2 mouse, int* connectionIndex) const;
  Vector2 PairEndpoint(int pairIndex, int endpoint) const;
  Vector2 NodePosition(int pairIndex, int endpoint) const;
  Vector2 BoardToScreen(Vector2 normalized) const;
  Vector2 ScreenToBoard(Vector2 point) const;
  std::vector<Vector2> PathToScreen(const std::vector<Vector2>& path) const;
  float BoardScale() const;
  float LineThickness() const;
  float NodeRadius() const;
  float SampleDistance() const;
  bool IsPairConnected(int pairIndex) const;

  std::string ResourcePath(const std::string& relative) const;
  std::string SavePath() const;

  void DrawBackground();
  void DrawMenu();
  void DrawLevelSelect();
  void DrawTutorial();
  void DrawSettings();
  void DrawGame();
  void DrawComplete();
  void DrawBoard();
  void DrawConnections();
  void DrawNodes();
  void DrawActivePath();
  void DrawSidePanel();
  void DrawToast();

  bool Button(Rectangle rect, const std::string& text, Icon icon, Color accent, float fontSize = 26.0f);
  bool IconButton(Rectangle rect, Icon icon, Color accent);
  void DrawIcon(Icon icon, Vector2 center, float size, Color color);
  void DrawTextAt(const std::string& text, Vector2 pos, float size, Color color);
  void DrawTextCentered(const std::string& text, Rectangle rect, float size, Color color);
  void DrawTextRight(const std::string& text, Vector2 pos, float size, Color color);
  void DrawPolyline(const std::vector<Vector2>& path, Color color, float thickness, float progress = 1.0f);
  void DrawStar(Vector2 center, float radius, Color color);
  void DrawStars(Vector2 start, int count, float radius);

  Font font_{};
  bool customFont_ = false;
  Texture2D background_{};
  bool hasBackground_ = false;
  std::vector<Level> levels_;
  Progress progress_;
  Screen screen_ = Screen::Menu;
  int currentLevel_ = 0;
  int tutorialPage_ = 0;
  int levelPage_ = 0;

  Rectangle board_{};
  Rectangle boardSafe_{};
  Rectangle panel_{};

  std::vector<Connection> connections_;
  ActivePath active_;
  float elapsed_ = 0.0f;
  float completionTime_ = 0.0f;
  int completionStars_ = 0;
  bool completionSaved_ = false;

  float now_ = 0.0f;
  float boardIntro_ = 0.0f;
  float toastTime_ = 0.0f;
  std::string toast_;
  Vector2 breakPoint_{0, 0};
  float breakPulse_ = 0.0f;

  const Color ink_ = Hex(0x3f4b5c);
  const Color muted_ = Hex(0x778394);
  const Color mint_ = Hex(0x78d6be);
  const Color peach_ = Hex(0xffb49b);
  const Color sky_ = Hex(0x8ccff0);
  const Color cream_ = Hex(0xfffbf5);
  const Color card_ = Hex(0xffffff);
};

void App::Run() {
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
  InitWindow(kScreenWidth, kScreenHeight, "清芽连线");
  SetWindowMinSize(1000, 680);
  SetTargetFPS(60);
  Load();

  while (!WindowShouldClose()) {
    float dt = std::min(GetFrameTime(), 1.0f / 20.0f);
    Update(dt);

    BeginDrawing();
    Draw();
    EndDrawing();
  }

  Unload();
  CloseWindow();
}

void App::Load() {
  levels_ = MakeLevels();
  progress_.bestTimes.assign(levels_.size(), -1.0f);
  progress_.bestStars.assign(levels_.size(), 0);

  std::string fontPath = ResourcePath("assets/fonts/cute_cn.ttf");
  if (FileExists(fontPath.c_str())) {
    int codepointCount = 0;
    int* codepoints = LoadCodepoints(kGlyphBank, &codepointCount);
    font_ = LoadFontEx(fontPath.c_str(), 96, codepoints, codepointCount);
    UnloadCodepoints(codepoints);
    if (font_.texture.id > 0) {
      customFont_ = true;
      SetTextureFilter(font_.texture, TEXTURE_FILTER_BILINEAR);
    }
  }
  if (!customFont_) {
    font_ = GetFontDefault();
  }

  std::string backgroundPath = ResourcePath("assets/images/pastel_background.png");
  if (FileExists(backgroundPath.c_str())) {
    background_ = LoadTexture(backgroundPath.c_str());
    hasBackground_ = background_.id > 0;
  }

  LoadProgress();
  if (progress_.fullscreen && !IsWindowFullscreen()) {
    ToggleFullscreen();
  }
}

void App::Unload() {
  SaveProgress();
  if (hasBackground_) UnloadTexture(background_);
  if (customFont_) UnloadFont(font_);
}

void App::Update(float dt) {
  now_ = GetTime();
  UpdateLayout();
  if (toastTime_ > 0.0f) toastTime_ = std::max(0.0f, toastTime_ - dt);
  if (breakPulse_ > 0.0f) breakPulse_ = std::max(0.0f, breakPulse_ - dt);
  if (boardIntro_ > 0.0f) boardIntro_ = std::max(0.0f, boardIntro_ - dt);

  if (screen_ == Screen::Game) {
    UpdateGame(dt);
  }
}

void App::UpdateLayout() {
  float w = static_cast<float>(GetScreenWidth());
  float h = static_cast<float>(GetScreenHeight());
  float margin = 34.0f;
  float top = 92.0f;
  float side = std::min(350.0f, std::max(286.0f, w * 0.26f));

  board_ = {margin, top, w - side - margin * 2.0f - 24.0f, h - top - 36.0f};
  panel_ = {board_.x + board_.width + 24.0f, top, side, board_.height};

  if (board_.width < 560.0f) {
    board_ = {28.0f, 104.0f, w - 56.0f, h - 252.0f};
    panel_ = {28.0f, board_.y + board_.height + 18.0f, w - 56.0f, 188.0f};
  }

  boardSafe_ = Inset(board_, LineThickness() * 1.2f);
}

std::string App::ResourcePath(const std::string& relative) const {
  std::string appDir = GetApplicationDirectory();
  std::string appPath = appDir + relative;
  if (FileExists(appPath.c_str())) return appPath;
  if (FileExists(relative.c_str())) return relative;
  std::string parentPath = "../" + relative;
  if (FileExists(parentPath.c_str())) return parentPath;
  return relative;
}

std::string App::SavePath() const {
  std::string appDir = GetApplicationDirectory();
  return appDir + "progress.txt";
}

void App::LoadProgress() {
  std::ifstream in(SavePath());
  if (!in) return;

  std::string key;
  while (in >> key) {
    if (key == "unlocked") {
      in >> progress_.unlocked;
    } else if (key == "symbols") {
      int value = 1;
      in >> value;
      progress_.showSymbols = value != 0;
    } else if (key == "fullscreen") {
      int value = 0;
      in >> value;
      progress_.fullscreen = value != 0;
    } else if (key == "animation") {
      in >> progress_.animationStrength;
      progress_.animationStrength = std::min(1.5f, std::max(0.2f, progress_.animationStrength));
    } else if (key == "best") {
      int number = 0;
      float time = -1.0f;
      int stars = 0;
      in >> number >> time >> stars;
      if (number >= 1 && number <= static_cast<int>(levels_.size())) {
        progress_.bestTimes[number - 1] = time;
        progress_.bestStars[number - 1] = std::max(0, std::min(3, stars));
      }
    } else {
      std::string rest;
      std::getline(in, rest);
    }
  }
  progress_.unlocked = std::max(1, std::min(static_cast<int>(levels_.size()), progress_.unlocked));
}

void App::SaveProgress() {
  std::ofstream out(SavePath(), std::ios::trunc);
  if (!out) return;

  out << "# Qingya Connecting progress\n";
  out << "unlocked " << progress_.unlocked << "\n";
  out << "symbols " << (progress_.showSymbols ? 1 : 0) << "\n";
  out << "fullscreen " << (progress_.fullscreen ? 1 : 0) << "\n";
  out << "animation " << progress_.animationStrength << "\n";
  for (size_t i = 0; i < levels_.size(); ++i) {
    if (progress_.bestTimes[i] >= 0.0f) {
      out << "best " << (i + 1) << " " << progress_.bestTimes[i] << " " << progress_.bestStars[i] << "\n";
    }
  }
}

void App::ResetProgress() {
  std::fill(progress_.bestTimes.begin(), progress_.bestTimes.end(), -1.0f);
  std::fill(progress_.bestStars.begin(), progress_.bestStars.end(), 0);
  progress_.unlocked = 1;
  SaveProgress();
  toast_ = "成绩已清空";
  toastTime_ = 1.8f;
}

void App::StartLevel(int index) {
  currentLevel_ = std::max(0, std::min(static_cast<int>(levels_.size()) - 1, index));
  connections_.clear();
  active_ = {};
  elapsed_ = 0.0f;
  completionTime_ = 0.0f;
  completionStars_ = 0;
  completionSaved_ = false;
  boardIntro_ = 0.6f;
  toast_ = "按住同色点开始连线";
  toastTime_ = 1.8f;
  screen_ = Screen::Game;
}

int App::StarsFor(float seconds, const Level& level) const {
  if (seconds <= level.threeStarTime) return 3;
  if (seconds <= level.twoStarTime) return 2;
  return 1;
}

void App::FinishLevel() {
  if (completionSaved_) return;

  const Level& level = levels_[currentLevel_];
  completionTime_ = elapsed_;
  completionStars_ = StarsFor(completionTime_, level);
  completionSaved_ = true;

  bool isNewBest = progress_.bestTimes[currentLevel_] < 0.0f ||
                   completionTime_ < progress_.bestTimes[currentLevel_];
  if (isNewBest) {
    progress_.bestTimes[currentLevel_] = completionTime_;
    progress_.bestStars[currentLevel_] = completionStars_;
  } else {
    progress_.bestStars[currentLevel_] = std::max(progress_.bestStars[currentLevel_], completionStars_);
  }
  progress_.unlocked = std::max(progress_.unlocked, std::min(static_cast<int>(levels_.size()), currentLevel_ + 2));
  SaveProgress();
  screen_ = Screen::Complete;
}

void App::UpdateGame(float dt) {
  elapsed_ += dt;
  Vector2 mouse = GetMousePosition();
  Vector2 mouseBoard = ScreenToBoard(mouse);

  if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
    int connectionIndex = -1;
    if (FindLineAt(mouse, &connectionIndex)) {
      RemoveConnection(connectionIndex);
      toast_ = "已删除一条线";
      toastTime_ = 1.4f;
      active_ = {};
    }
  }

  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !active_.active) {
    int pairIndex = -1;
    int endpoint = 0;
    if (FindNodeAt(mouse, &pairIndex, &endpoint)) {
      StartActivePath(pairIndex, endpoint);
    }
  }

  if (active_.active && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
    active_.holdTime += dt;
    if (!active_.drawing && active_.holdTime >= 0.10f) {
      active_.drawing = true;
    }

    if (active_.drawing) {
      Vector2 last = active_.path.back();
      if (Distance(BoardToScreen(last), mouse) >= SampleDistance()) {
        std::string reason;
        if (!ValidateNewSegment(last, mouseBoard, &reason)) {
          CancelActivePath(reason, mouse);
        } else {
          active_.path.push_back(mouseBoard);
        }
      }
    }
  }

  if (active_.active && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
    TryCompleteActivePath();
  }
}

void App::StartActivePath(int pairIndex, int endpoint) {
  int existing = FindConnection(pairIndex);
  if (existing >= 0) RemoveConnection(existing);

  active_ = {};
  active_.active = true;
  active_.drawing = false;
  active_.pairIndex = pairIndex;
  active_.fromEndpoint = endpoint;
  active_.holdTime = 0.0f;
  active_.path.push_back(PairEndpoint(pairIndex, endpoint));
}

void App::CancelActivePath(const std::string& message, Vector2 where) {
  active_ = {};
  toast_ = message;
  toastTime_ = 1.5f;
  breakPoint_ = where;
  breakPulse_ = 0.42f;
}

void App::TryCompleteActivePath() {
  if (!active_.active) return;

  if (!active_.drawing || active_.pairIndex < 0) {
    active_ = {};
    return;
  }

  int targetEndpoint = 1 - active_.fromEndpoint;
  Vector2 target = PairEndpoint(active_.pairIndex, targetEndpoint);
  Vector2 targetScreen = BoardToScreen(target);
  Vector2 mouse = GetMousePosition();

  if (Distance(mouse, targetScreen) > NodeRadius() + 18.0f * BoardScale()) {
    CancelActivePath("松开在同色点上完成连接", mouse);
    return;
  }

  Vector2 last = active_.path.back();
  std::string reason;
  if (!ValidateNewSegment(last, target, &reason)) {
    CancelActivePath(reason, mouse);
    return;
  }

  active_.path.push_back(target);
  Connection connection;
  connection.pairIndex = active_.pairIndex;
  connection.fromEndpoint = active_.fromEndpoint;
  connection.path = active_.path;
  connection.createdAt = now_;
  connections_.push_back(std::move(connection));
  active_ = {};

  if (static_cast<int>(connections_.size()) == static_cast<int>(levels_[currentLevel_].pairs.size())) {
    FinishLevel();
  }
}

bool App::ValidateNewSegment(Vector2 from, Vector2 to, std::string* reason) const {
  if (!CheckCollisionPointRec(BoardToScreen(to), boardSafe_)) {
    if (reason) *reason = "碰到边框，断开了";
    return false;
  }
  if (SegmentHitsConnections(from, to) || SegmentHitsActivePath(from, to)) {
    if (reason) *reason = "线交叉，断开了";
    return false;
  }
  return true;
}

bool App::SegmentHitsConnections(Vector2 from, Vector2 to) const {
  Vector2 fromScreen = BoardToScreen(from);
  Vector2 toScreen = BoardToScreen(to);
  float nearLine = LineThickness() * 0.45f;
  for (const Connection& connection : connections_) {
    if (connection.pairIndex == active_.pairIndex) continue;
    for (size_t i = 1; i < connection.path.size(); ++i) {
      Vector2 a = BoardToScreen(connection.path[i - 1]);
      Vector2 b = BoardToScreen(connection.path[i]);
      if (SegmentsIntersect(fromScreen, toScreen, a, b)) {
        return true;
      }
      if (DistancePointToSegment(fromScreen, a, b) < nearLine ||
          DistancePointToSegment(toScreen, a, b) < nearLine) {
        return true;
      }
    }
  }
  return false;
}

bool App::SegmentHitsActivePath(Vector2 from, Vector2 to) const {
  if (active_.path.size() < 3) return false;
  Vector2 fromScreen = BoardToScreen(from);
  Vector2 toScreen = BoardToScreen(to);
  for (size_t i = 1; i + 1 < active_.path.size(); ++i) {
    Vector2 a = BoardToScreen(active_.path[i - 1]);
    Vector2 b = BoardToScreen(active_.path[i]);
    if (SamePoint(a, fromScreen) || SamePoint(b, fromScreen)) continue;
    if (SegmentsIntersect(fromScreen, toScreen, a, b)) return true;
  }
  return false;
}

int App::FindConnection(int pairIndex) const {
  for (int i = 0; i < static_cast<int>(connections_.size()); ++i) {
    if (connections_[i].pairIndex == pairIndex) return i;
  }
  return -1;
}

void App::RemoveConnection(int connectionIndex) {
  if (connectionIndex < 0 || connectionIndex >= static_cast<int>(connections_.size())) return;
  connections_.erase(connections_.begin() + connectionIndex);
}

bool App::FindNodeAt(Vector2 mouse, int* pairIndex, int* endpoint) const {
  float best = std::numeric_limits<float>::max();
  int bestPair = -1;
  int bestEndpoint = 0;
  const Level& level = levels_[currentLevel_];
  for (int i = 0; i < static_cast<int>(level.pairs.size()); ++i) {
    for (int e = 0; e < 2; ++e) {
      Vector2 pos = NodePosition(i, e);
      float dist = Distance(mouse, pos);
      if (dist < best && dist <= NodeRadius() + 12.0f * BoardScale()) {
        best = dist;
        bestPair = i;
        bestEndpoint = e;
      }
    }
  }
  if (bestPair >= 0) {
    *pairIndex = bestPair;
    *endpoint = bestEndpoint;
    return true;
  }
  return false;
}

bool App::FindLineAt(Vector2 mouse, int* connectionIndex) const {
  float threshold = LineThickness() * 0.95f;
  for (int i = static_cast<int>(connections_.size()) - 1; i >= 0; --i) {
    const Connection& connection = connections_[i];
    for (size_t j = 1; j < connection.path.size(); ++j) {
      Vector2 a = BoardToScreen(connection.path[j - 1]);
      Vector2 b = BoardToScreen(connection.path[j]);
      if (DistancePointToSegment(mouse, a, b) <= threshold) {
        *connectionIndex = i;
        return true;
      }
    }
  }
  return false;
}

Vector2 App::PairEndpoint(int pairIndex, int endpoint) const {
  const PairDef& pair = levels_[currentLevel_].pairs[pairIndex];
  return endpoint == 0 ? pair.a : pair.b;
}

Vector2 App::NodePosition(int pairIndex, int endpoint) const {
  return BoardToScreen(PairEndpoint(pairIndex, endpoint));
}

Vector2 App::BoardToScreen(Vector2 normalized) const {
  return {
      board_.x + normalized.x * board_.width,
      board_.y + normalized.y * board_.height,
  };
}

Vector2 App::ScreenToBoard(Vector2 point) const {
  return {
      (point.x - board_.x) / std::max(1.0f, board_.width),
      (point.y - board_.y) / std::max(1.0f, board_.height),
  };
}

std::vector<Vector2> App::PathToScreen(const std::vector<Vector2>& path) const {
  std::vector<Vector2> result;
  result.reserve(path.size());
  for (Vector2 point : path) {
    result.push_back(BoardToScreen(point));
  }
  return result;
}

float App::BoardScale() const {
  float xScale = board_.width / kBaseBoardWidth;
  float yScale = board_.height / kBaseBoardHeight;
  return std::max(0.35f, std::min(xScale, yScale));
}

float App::LineThickness() const {
  return kLineThickness * BoardScale();
}

float App::NodeRadius() const {
  return kNodeRadius * BoardScale();
}

float App::SampleDistance() const {
  return kSampleDistance * BoardScale();
}

bool App::IsPairConnected(int pairIndex) const {
  return FindConnection(pairIndex) >= 0;
}

void App::Draw() {
  DrawBackground();
  switch (screen_) {
    case Screen::Menu:
      DrawMenu();
      break;
    case Screen::LevelSelect:
      DrawLevelSelect();
      break;
    case Screen::Tutorial:
      DrawTutorial();
      break;
    case Screen::Settings:
      DrawSettings();
      break;
    case Screen::Game:
      DrawGame();
      break;
    case Screen::Complete:
      DrawComplete();
      break;
  }
}

void App::DrawBackground() {
  ClearBackground(Hex(0xf7fbf6));
  int w = GetScreenWidth();
  int h = GetScreenHeight();
  if (hasBackground_) {
    Rectangle src = {0, 0, static_cast<float>(background_.width), static_cast<float>(background_.height)};
    Rectangle dst = {0, 0, static_cast<float>(w), static_cast<float>(h)};
    DrawTexturePro(background_, src, dst, {0, 0}, 0.0f, WHITE);
  } else {
    DrawRectangleGradientV(0, 0, w, h, Hex(0xf4fff8), Hex(0xfff4ed));
  }
  DrawRectangle(0, 0, w, h, Fade(WHITE, 0.16f));
}

void App::DrawMenu() {
  float w = static_cast<float>(GetScreenWidth());
  float h = static_cast<float>(GetScreenHeight());

  DrawTextCentered("清芽连线", {0, 82, w, 76}, 58.0f, ink_);
  DrawTextCentered("自由画线，把同色小点轻轻牵在一起", {0, 154, w, 44}, 24.0f, muted_);

  Rectangle main = {w * 0.5f - 170.0f, h * 0.5f - 86.0f, 340.0f, 58.0f};
  if (Button(main, "开始游戏", Icon::Play, mint_, 29.0f)) {
    StartLevel(std::max(0, std::min(progress_.unlocked - 1, static_cast<int>(levels_.size()) - 1)));
  }
  if (Button({main.x, main.y + 74.0f, main.width, main.height}, "关卡选择", Icon::Grid, sky_, 28.0f)) {
    screen_ = Screen::LevelSelect;
  }
  if (Button({main.x, main.y + 148.0f, main.width, main.height}, "新手教程", Icon::Book, peach_, 28.0f)) {
    tutorialPage_ = 0;
    screen_ = Screen::Tutorial;
  }
  if (Button({main.x, main.y + 222.0f, main.width, main.height}, "设置", Icon::Gear, Hex(0xeecb73), 28.0f)) {
    screen_ = Screen::Settings;
  }

  int finished = 0;
  for (int stars : progress_.bestStars) {
    if (stars > 0) ++finished;
  }
  DrawTextCentered(TextFormat("已完成 %d / %d", finished, static_cast<int>(levels_.size())),
                   {0, h - 94.0f, w, 36.0f}, 23.0f, muted_);
}

void App::DrawLevelSelect() {
  float w = static_cast<float>(GetScreenWidth());
  float h = static_cast<float>(GetScreenHeight());
  DrawTextCentered("关卡选择", {0, 38, w, 58}, 44.0f, ink_);
  if (IconButton({30, 32, 52, 52}, Icon::Back, mint_)) {
    screen_ = Screen::Menu;
  }

  constexpr int columns = 5;
  constexpr int rows = 5;
  constexpr int levelsPerPage = columns * rows;
  int totalPages = std::max(1, (static_cast<int>(levels_.size()) + levelsPerPage - 1) / levelsPerPage);
  levelPage_ = std::max(0, std::min(totalPages - 1, levelPage_));

  float gridW = std::min(w - 96.0f, 1060.0f);
  float gapX = 16.0f;
  float gapY = 12.0f;
  float cardW = (gridW - static_cast<float>(columns - 1) * gapX) / static_cast<float>(columns);
  float startY = 112.0f;
  float cardH = std::min(104.0f, (h - startY - 84.0f - static_cast<float>(rows - 1) * gapY) / static_cast<float>(rows));
  cardH = std::max(76.0f, cardH);
  float startX = (w - gridW) * 0.5f;
  int firstLevel = levelPage_ * levelsPerPage;
  int lastLevel = std::min(static_cast<int>(levels_.size()), firstLevel + levelsPerPage);

  for (int i = firstLevel; i < lastLevel; ++i) {
    int slot = i - firstLevel;
    int col = slot % columns;
    int row = slot / columns;
    Rectangle rect = {startX + col * (cardW + gapX), startY + row * (cardH + gapY), cardW, cardH};
    Vector2 mouse = GetMousePosition();
    bool hover = CheckCollisionPointRec(mouse, rect);
    float scale = 1.0f + (hover ? 0.018f : 0.0f) * progress_.animationStrength;
    Rectangle r = ScaleFromCenter(rect, scale);
    Color accent = PairColors()[i % PairColors().size()];
    DrawRectangleRounded({r.x + 3, r.y + 5, r.width, r.height}, Roundness(r, 8.0f), 12, Fade(Hex(0x6b7482), 0.10f));
    DrawRectangleRounded(r, Roundness(r, 8.0f), 12, Fade(card_, 0.92f));
    DrawRectangleRoundedLinesEx(r, Roundness(r, 8.0f), 12, 2.0f, Fade(accent, hover ? 0.80f : 0.42f));
    DrawTextAt(TextFormat("第 %d 关", levels_[i].number), {r.x + 16.0f, r.y + 11.0f}, 20.0f, ink_);
    DrawTextAt(levels_[i].name, {r.x + 16.0f, r.y + 38.0f}, 26.0f, accent);
    DrawTextAt(TextFormat("%d 组配对", static_cast<int>(levels_[i].pairs.size())),
               {r.x + 16.0f, r.y + cardH - 34.0f}, 17.0f, muted_);
    DrawStars({r.x + 18.0f, r.y + cardH - 12.0f}, progress_.bestStars[i], 7.0f);
    if (progress_.bestTimes[i] >= 0.0f) {
      DrawTextRight(FormatTime(progress_.bestTimes[i]), {r.x + r.width - 14.0f, r.y + cardH - 24.0f}, 17.0f, muted_);
    }
    if (hover && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
      StartLevel(i);
    }
  }

  if (totalPages > 1) {
    Rectangle prev = {w * 0.5f - 236.0f, h - 68.0f, 148.0f, 48.0f};
    Rectangle next = {w * 0.5f + 88.0f, h - 68.0f, 148.0f, 48.0f};
    if (Button(prev, "上一页", Icon::Back, levelPage_ > 0 ? sky_ : Hex(0xbac4cf), 22.0f)) {
      levelPage_ = std::max(0, levelPage_ - 1);
    }
    if (Button(next, "下一页", Icon::Next, levelPage_ + 1 < totalPages ? mint_ : Hex(0xbac4cf), 22.0f)) {
      levelPage_ = std::min(totalPages - 1, levelPage_ + 1);
    }
    DrawTextCentered(TextFormat("%d / %d", levelPage_ + 1, totalPages), {0, h - 62.0f, w, 38.0f}, 21.0f, muted_);
  }
}

void App::DrawTutorial() {
  float w = static_cast<float>(GetScreenWidth());
  float h = static_cast<float>(GetScreenHeight());
  if (IconButton({30, 32, 52, 52}, Icon::Back, mint_)) {
    screen_ = Screen::Menu;
  }

  std::vector<std::string> titles = {
      "按住同色点",
      "自由画路线",
      "删线与星级",
  };
  std::vector<std::string> bodies = {
      "左键长按一个点，拖到同色的另一个点后松开。",
      "路线可以弯成任何形状；碰到边框或已有线就会断开。",
      "右键点击已连接的线可以删除，完成越快星级越高。",
  };

  DrawTextCentered("新手教程", {0, 38, w, 58}, 44.0f, ink_);
  Rectangle card = {w * 0.5f - 360.0f, 126.0f, 720.0f, h - 250.0f};
  DrawRectangleRounded({card.x + 4, card.y + 6, card.width, card.height}, Roundness(card, 8.0f), 12, Fade(Hex(0x67717f), 0.09f));
  DrawRectangleRounded(card, Roundness(card, 8.0f), 12, Fade(card_, 0.88f));
  DrawTextCentered(titles[tutorialPage_], {card.x, card.y + 28.0f, card.width, 48.0f}, 34.0f, ink_);
  DrawTextCentered(bodies[tutorialPage_], {card.x + 50.0f, card.y + 84.0f, card.width - 100.0f, 44.0f}, 23.0f, muted_);

  Rectangle demo = {card.x + 82.0f, card.y + 160.0f, card.width - 164.0f, card.height - 220.0f};
  DrawRectangleRounded(demo, Roundness(demo, 8.0f), 14, Fade(Hex(0xf7fffb), 0.95f));
  DrawRectangleRoundedLinesEx(demo, Roundness(demo, 8.0f), 14, 2.0f, Fade(mint_, 0.38f));

  Vector2 a = {demo.x + demo.width * 0.20f, demo.y + demo.height * 0.34f};
  Vector2 b = {demo.x + demo.width * 0.80f, demo.y + demo.height * 0.66f};
  Vector2 c = {demo.x + demo.width * 0.22f, demo.y + demo.height * 0.74f};
  Vector2 d = {demo.x + demo.width * 0.78f, demo.y + demo.height * 0.30f};

  if (tutorialPage_ == 0) {
    std::vector<Vector2> path = {a, {demo.x + demo.width * 0.40f, demo.y + demo.height * 0.28f},
                                 {demo.x + demo.width * 0.63f, demo.y + demo.height * 0.52f}, b};
    DrawPolyline(path, Hex(0xf36f7b), 13.0f, 0.72f + 0.18f * std::sin(now_ * 2.6f));
  } else if (tutorialPage_ == 1) {
    std::vector<Vector2> path = {a, {demo.x + demo.width * 0.38f, demo.y + demo.height * 0.22f},
                                 {demo.x + demo.width * 0.62f, demo.y + demo.height * 0.80f}, b};
    DrawPolyline(path, Hex(0x45b99a), 13.0f, 1.0f);
    DrawLineEx({demo.x + demo.width * 0.18f, demo.y + demo.height * 0.90f},
               {demo.x + demo.width * 0.88f, demo.y + demo.height * 0.14f}, 5.0f, Fade(Hex(0xf36f7b), 0.32f));
  } else {
    std::vector<Vector2> path = {c, {demo.x + demo.width * 0.34f, demo.y + demo.height * 0.52f},
                                 {demo.x + demo.width * 0.58f, demo.y + demo.height * 0.58f}, d};
    DrawPolyline(path, Hex(0x4b9ee8), 13.0f, 1.0f);
    DrawIcon(Icon::Trash, {demo.x + demo.width * 0.50f, demo.y + demo.height * 0.55f}, 28.0f, Hex(0x3f4b5c));
    DrawStars({demo.x + demo.width * 0.40f, demo.y + demo.height * 0.18f}, 3, 15.0f);
  }

  auto drawDemoNode = [&](Vector2 p, Color color, const char* label) {
    DrawCircleV(p, kNodeRadius + 5.0f, Fade(WHITE, 0.92f));
    DrawCircleV(p, kNodeRadius, color);
    DrawTextCentered(label, {p.x - 20.0f, p.y - 16.0f, 40.0f, 32.0f}, 24.0f, WHITE);
  };
  drawDemoNode(a, Hex(0xf36f7b), "1");
  drawDemoNode(b, Hex(0xf36f7b), "1");
  drawDemoNode(c, Hex(0x4b9ee8), "2");
  drawDemoNode(d, Hex(0x4b9ee8), "2");

  Rectangle prev = {w * 0.5f - 226.0f, h - 86.0f, 150.0f, 52.0f};
  Rectangle next = {w * 0.5f + 76.0f, h - 86.0f, 150.0f, 52.0f};
  if (Button(prev, "上一页", Icon::Back, sky_, 24.0f)) {
    tutorialPage_ = std::max(0, tutorialPage_ - 1);
  }
  if (Button(next, tutorialPage_ == 2 ? "开始" : "下一页", tutorialPage_ == 2 ? Icon::Play : Icon::Next, mint_, 24.0f)) {
    if (tutorialPage_ == 2) {
      StartLevel(0);
    } else {
      tutorialPage_ = std::min(2, tutorialPage_ + 1);
    }
  }

  DrawTextCentered(TextFormat("%d / 3", tutorialPage_ + 1), {0, h - 83.0f, w, 36.0f}, 22.0f, muted_);
}

void App::DrawSettings() {
  float w = static_cast<float>(GetScreenWidth());
  float h = static_cast<float>(GetScreenHeight());
  if (IconButton({30, 32, 52, 52}, Icon::Back, mint_)) {
    screen_ = Screen::Menu;
  }
  DrawTextCentered("设置", {0, 38, w, 58}, 44.0f, ink_);

  Rectangle cardRect = {w * 0.5f - 330.0f, 136.0f, 660.0f, h - 226.0f};
  DrawRectangleRounded({cardRect.x + 4, cardRect.y + 6, cardRect.width, cardRect.height}, Roundness(cardRect, 8.0f), 12,
                       Fade(Hex(0x67717f), 0.09f));
  DrawRectangleRounded(cardRect, Roundness(cardRect, 8.0f), 12, Fade(card_, 0.90f));

  float y = cardRect.y + 48.0f;
  DrawTextAt("动画强度", {cardRect.x + 44.0f, y + 10.0f}, 27.0f, ink_);
  if (IconButton({cardRect.x + 346.0f, y, 48.0f, 48.0f}, Icon::Minus, sky_)) {
    progress_.animationStrength = std::max(0.2f, progress_.animationStrength - 0.1f);
    SaveProgress();
  }
  Rectangle slider = {cardRect.x + 410.0f, y + 19.0f, 110.0f, 10.0f};
  DrawRectangleRounded(slider, Roundness(slider, 5.0f), 8, Fade(muted_, 0.18f));
  float knobX = slider.x + (progress_.animationStrength - 0.2f) / 1.3f * slider.width;
  DrawCircleV({knobX, slider.y + 5.0f}, 13.0f, peach_);
  if (IconButton({cardRect.x + 536.0f, y, 48.0f, 48.0f}, Icon::Plus, sky_)) {
    progress_.animationStrength = std::min(1.5f, progress_.animationStrength + 0.1f);
    SaveProgress();
  }

  y += 86.0f;
  DrawTextAt("色盲辅助符号", {cardRect.x + 44.0f, y + 10.0f}, 27.0f, ink_);
  if (Button({cardRect.x + 386.0f, y, 198.0f, 50.0f}, progress_.showSymbols ? "开启" : "关闭", Icon::Book,
             progress_.showSymbols ? mint_ : Hex(0xbac4cf), 24.0f)) {
    progress_.showSymbols = !progress_.showSymbols;
    SaveProgress();
  }

  y += 86.0f;
  DrawTextAt("全屏", {cardRect.x + 44.0f, y + 10.0f}, 27.0f, ink_);
  if (Button({cardRect.x + 386.0f, y, 198.0f, 50.0f}, IsWindowFullscreen() ? "开启" : "关闭", Icon::Gear,
             IsWindowFullscreen() ? mint_ : Hex(0xbac4cf), 24.0f)) {
    ToggleFullscreen();
    progress_.fullscreen = IsWindowFullscreen();
    SaveProgress();
  }

  y += 108.0f;
  if (Button({cardRect.x + 180.0f, y, 300.0f, 54.0f}, "清空成绩", Icon::Trash, Hex(0xf36f7b), 25.0f)) {
    ResetProgress();
  }

  DrawTextCentered("不配备声音，专注安静解谜。", {cardRect.x, cardRect.y + cardRect.height - 68.0f, cardRect.width, 34.0f},
                   21.0f, muted_);
  DrawToast();
}

void App::DrawGame() {
  DrawBoard();
  DrawSidePanel();
  DrawToast();
}

void App::DrawComplete() {
  DrawBoard();
  DrawSidePanel();

  float w = static_cast<float>(GetScreenWidth());
  float h = static_cast<float>(GetScreenHeight());
  DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(Hex(0xf7fbf6), 0.42f));
  Rectangle dialog = {w * 0.5f - 270.0f, h * 0.5f - 202.0f, 540.0f, 404.0f};
  DrawRectangleRounded({dialog.x + 5, dialog.y + 8, dialog.width, dialog.height}, Roundness(dialog, 8.0f), 12,
                       Fade(Hex(0x67717f), 0.13f));
  DrawRectangleRounded(dialog, Roundness(dialog, 8.0f), 12, Fade(card_, 0.95f));
  DrawTextCentered("完成！", {dialog.x, dialog.y + 38.0f, dialog.width, 56.0f}, 44.0f, ink_);
  DrawStars({dialog.x + dialog.width * 0.5f - 54.0f, dialog.y + 126.0f}, completionStars_, 24.0f);
  DrawTextCentered(TextFormat("用时 %s", FormatTime(completionTime_).c_str()),
                   {dialog.x, dialog.y + 174.0f, dialog.width, 42.0f}, 27.0f, muted_);

  Rectangle a = {dialog.x + 70.0f, dialog.y + 246.0f, 180.0f, 52.0f};
  Rectangle b = {dialog.x + 290.0f, dialog.y + 246.0f, 180.0f, 52.0f};
  if (currentLevel_ + 1 < static_cast<int>(levels_.size())) {
    if (Button(a, "下一关", Icon::Next, mint_, 24.0f)) {
      StartLevel(currentLevel_ + 1);
    }
  } else {
    if (Button(a, "关卡", Icon::Grid, mint_, 24.0f)) {
      screen_ = Screen::LevelSelect;
    }
  }
  if (Button(b, "重玩", Icon::Reset, sky_, 24.0f)) {
    StartLevel(currentLevel_);
  }
  if (Button({dialog.x + 180.0f, dialog.y + 320.0f, 180.0f, 50.0f}, "菜单", Icon::Home, peach_, 24.0f)) {
    screen_ = Screen::Menu;
  }
}

void App::DrawBoard() {
  const Level& level = levels_[currentLevel_];
  float introScale = boardIntro_ > 0.0f ? 0.98f + EaseOutBack(1.0f - boardIntro_ / 0.6f) * 0.02f : 1.0f;
  Rectangle boardDraw = ScaleFromCenter(board_, introScale);
  DrawRectangleRounded({boardDraw.x + 5, boardDraw.y + 7, boardDraw.width, boardDraw.height}, Roundness(boardDraw, 10.0f), 16,
                       Fade(Hex(0x6b7482), 0.10f));
  DrawRectangleRounded(boardDraw, Roundness(boardDraw, 10.0f), 16, Fade(cream_, 0.88f));
  DrawRectangleRoundedLinesEx(boardDraw, Roundness(boardDraw, 10.0f), 16, 3.0f, Fade(mint_, 0.42f));

  DrawTextAt(TextFormat("第 %d 关  %s", level.number, level.name.c_str()), {board_.x + 10.0f, board_.y - 58.0f}, 34.0f, ink_);
  DrawTextRight(TextFormat("计时 %s", FormatTime(elapsed_).c_str()), {board_.x + board_.width - 4.0f, board_.y - 50.0f},
                26.0f, muted_);

  DrawConnections();
  DrawActivePath();
  DrawNodes();

  if (breakPulse_ > 0.0f) {
    float p = 1.0f - breakPulse_ / 0.42f;
    float scale = BoardScale();
    DrawRing(breakPoint_, (8.0f + p * 36.0f) * scale, (10.0f + p * 40.0f) * scale, 0, 360, 36,
             Fade(Hex(0xf36f7b), 1.0f - p));
  }
}

void App::DrawConnections() {
  const Level& level = levels_[currentLevel_];
  for (const Connection& connection : connections_) {
    const PairDef& pair = level.pairs[connection.pairIndex];
    float age = now_ - connection.createdAt;
    float progress = EaseOutCubic(std::min(1.0f, age * 2.2f));
    std::vector<Vector2> path = PathToScreen(connection.path);
    DrawPolyline(path, Fade(WHITE, 0.78f), LineThickness() + 8.0f * BoardScale(), progress);
    DrawPolyline(path, pair.color, LineThickness(), progress);
  }
}

void App::DrawNodes() {
  const Level& level = levels_[currentLevel_];
  Vector2 mouse = GetMousePosition();
  for (int i = 0; i < static_cast<int>(level.pairs.size()); ++i) {
    for (int endpoint = 0; endpoint < 2; ++endpoint) {
      Vector2 pos = NodePosition(i, endpoint);
      bool hover = Distance(mouse, pos) <= NodeRadius() + 8.0f * BoardScale();
      bool connected = IsPairConnected(i);
      bool activeHere = active_.active && active_.pairIndex == i && active_.fromEndpoint == endpoint;
      float pulse = std::sin(now_ * 5.2f + static_cast<float>(i) * 0.8f + endpoint) * 0.035f * progress_.animationStrength;
      float scale = 1.0f + pulse + (hover ? 0.12f : 0.0f) + (activeHere ? 0.14f : 0.0f);
      if (connected) scale += 0.04f;
      float r = NodeRadius() * scale;

      float boardScale = BoardScale();
      DrawCircleV({pos.x + 2.0f * boardScale, pos.y + 3.0f * boardScale}, r + 5.0f * boardScale,
                  Fade(Hex(0x607080), 0.12f));
      DrawCircleV(pos, r + 7.0f * boardScale, Fade(WHITE, 0.88f));
      DrawCircleV(pos, r + 3.0f * boardScale, Fade(level.pairs[i].color, connected ? 0.50f : 0.32f));
      DrawCircleV(pos, r, level.pairs[i].color);
      DrawCircleV({pos.x - r * 0.32f, pos.y - r * 0.34f}, r * 0.28f, Fade(WHITE, 0.42f));
      if (progress_.showSymbols) {
        DrawTextCentered(level.pairs[i].symbol, {pos.x - r, pos.y - r * 0.78f, r * 2.0f, r * 1.56f},
                         24.0f * boardScale, WHITE);
      }
    }
  }
}

void App::DrawActivePath() {
  if (!active_.active) return;
  const PairDef& pair = levels_[currentLevel_].pairs[active_.pairIndex];
  if (active_.drawing && active_.path.size() >= 2) {
    std::vector<Vector2> path = PathToScreen(active_.path);
    DrawPolyline(path, Fade(WHITE, 0.76f), LineThickness() + 8.0f * BoardScale(), 1.0f);
    DrawPolyline(path, Fade(pair.color, 0.88f), LineThickness(), 1.0f);
  } else {
    Vector2 pos = BoardToScreen(active_.path.front());
    float hold = Clamp01(active_.holdTime / 0.10f);
    DrawRing(pos, NodeRadius() + 8.0f * BoardScale(), NodeRadius() + 12.0f * BoardScale(), -90.0f,
             -90.0f + hold * 360.0f, 40,
             Fade(pair.color, 0.78f));
  }
}

void App::DrawSidePanel() {
  const Level& level = levels_[currentLevel_];
  DrawRectangleRounded({panel_.x + 4, panel_.y + 6, panel_.width, panel_.height}, Roundness(panel_, 8.0f), 12,
                       Fade(Hex(0x67717f), 0.09f));
  DrawRectangleRounded(panel_, Roundness(panel_, 8.0f), 12, Fade(card_, 0.86f));

  float x = panel_.x + 26.0f;
  float y = panel_.y + 28.0f;
  DrawTextAt("当前关卡", {x, y}, 20.0f, muted_);
  DrawTextAt(TextFormat("第 %d 关 %s", level.number, level.name.c_str()), {x, y + 28.0f}, 30.0f, ink_);

  y += 86.0f;
  DrawTextAt("用时", {x, y}, 20.0f, muted_);
  DrawTextAt(FormatTime(elapsed_), {x, y + 26.0f}, 34.0f, Hex(0x4b9ee8));

  y += 86.0f;
  DrawTextAt("目标", {x, y}, 20.0f, muted_);
  DrawTextAt(TextFormat("三星 %s   二星 %s", FormatTime(level.threeStarTime).c_str(), FormatTime(level.twoStarTime).c_str()),
             {x, y + 28.0f}, 22.0f, ink_);
  DrawStars({x, y + 68.0f}, StarsFor(elapsed_, level), 12.0f);

  y += 112.0f;
  float buttonW = panel_.width - 52.0f;
  if (Button({x, y, buttonW, 48.0f}, "重新开始", Icon::Reset, sky_, 23.0f)) {
    StartLevel(currentLevel_);
  }
  y += 62.0f;
  if (Button({x, y, buttonW, 48.0f}, "关卡选择", Icon::Grid, mint_, 23.0f)) {
    screen_ = Screen::LevelSelect;
  }
  y += 62.0f;
  if (Button({x, y, buttonW, 48.0f}, "设置", Icon::Gear, peach_, 23.0f)) {
    screen_ = Screen::Settings;
  }
  y += 62.0f;
  if (Button({x, y, buttonW, 48.0f}, "菜单", Icon::Home, Hex(0xeecb73), 23.0f)) {
    screen_ = Screen::Menu;
  }
}

void App::DrawToast() {
  if (toastTime_ <= 0.0f || toast_.empty()) return;
  float w = static_cast<float>(GetScreenWidth());
  float alpha = Clamp01(toastTime_ / 0.35f);
  Vector2 measure = MeasureTextEx(font_, toast_.c_str(), 22.0f, 1.0f);
  Rectangle rect = {w * 0.5f - measure.x * 0.5f - 24.0f, 24.0f, measure.x + 48.0f, 42.0f};
  DrawRectangleRounded(rect, Roundness(rect, 8.0f), 10, Fade(Hex(0x3f4b5c), 0.88f * alpha));
  DrawTextCentered(toast_, rect, 22.0f, Fade(WHITE, alpha));
}

bool App::Button(Rectangle rect, const std::string& text, Icon icon, Color accent, float fontSize) {
  Vector2 mouse = GetMousePosition();
  bool hover = CheckCollisionPointRec(mouse, rect);
  bool down = hover && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
  float wobble = hover ? std::sin(now_ * 12.0f) * 0.004f * progress_.animationStrength : 0.0f;
  float scale = 1.0f + (hover ? 0.022f : 0.0f) - (down ? 0.018f : 0.0f) + wobble;
  Rectangle r = ScaleFromCenter(rect, scale);

  Color fill = hover ? Fade(accent, 0.95f) : Fade(accent, 0.82f);
  DrawRectangleRounded({r.x + 2, r.y + 4, r.width, r.height}, Roundness(r, 8.0f), 12, Fade(Hex(0x5f6d7d), 0.13f));
  DrawRectangleRounded(r, Roundness(r, 8.0f), 12, fill);
  DrawRectangleRoundedLinesEx(r, Roundness(r, 8.0f), 12, 1.6f, Fade(WHITE, 0.65f));

  float iconSpace = icon == Icon::None ? 0.0f : 34.0f;
  Vector2 textSize = MeasureTextEx(font_, text.c_str(), fontSize, 1.0f);
  float total = textSize.x + iconSpace;
  float startX = r.x + (r.width - total) * 0.5f;
  if (icon != Icon::None) {
    DrawIcon(icon, {startX + 13.0f, r.y + r.height * 0.5f}, 22.0f, WHITE);
    startX += iconSpace;
  }
  DrawTextAt(text, {startX, r.y + (r.height - textSize.y) * 0.5f - 1.0f}, fontSize, WHITE);

  return hover && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

bool App::IconButton(Rectangle rect, Icon icon, Color accent) {
  Vector2 mouse = GetMousePosition();
  bool hover = CheckCollisionPointRec(mouse, rect);
  bool down = hover && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
  float scale = 1.0f + (hover ? 0.06f : 0.0f) - (down ? 0.04f : 0.0f);
  Rectangle r = ScaleFromCenter(rect, scale);
  DrawRectangleRounded({r.x + 2, r.y + 3, r.width, r.height}, Roundness(r, 8.0f), 10, Fade(Hex(0x5f6d7d), 0.10f));
  DrawRectangleRounded(r, Roundness(r, 8.0f), 10, hover ? accent : Fade(WHITE, 0.84f));
  DrawIcon(icon, {r.x + r.width * 0.5f, r.y + r.height * 0.5f}, 25.0f, hover ? WHITE : ink_);
  return hover && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
}

void App::DrawIcon(Icon icon, Vector2 center, float size, Color color) {
  float s = size;
  switch (icon) {
    case Icon::Play:
      DrawTriangle({center.x - s * 0.32f, center.y - s * 0.45f}, {center.x - s * 0.32f, center.y + s * 0.45f},
                   {center.x + s * 0.48f, center.y}, color);
      break;
    case Icon::Grid:
      for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 2; ++x) {
          Rectangle cell = {center.x - s * 0.48f + x * s * 0.54f, center.y - s * 0.48f + y * s * 0.54f,
                            s * 0.34f, s * 0.34f};
          DrawRectangleRounded(cell, Roundness(cell, 4.0f), 6, color);
        }
      }
      break;
    case Icon::Gear:
      DrawCircleLines(static_cast<int>(center.x), static_cast<int>(center.y), s * 0.40f, color);
      DrawCircleV(center, s * 0.14f, color);
      for (int i = 0; i < 8; ++i) {
        float a = i * PI / 4.0f;
        DrawLineEx({center.x + std::cos(a) * s * 0.47f, center.y + std::sin(a) * s * 0.47f},
                   {center.x + std::cos(a) * s * 0.60f, center.y + std::sin(a) * s * 0.60f}, 2.2f, color);
      }
      break;
    case Icon::Book:
      DrawRectangleLinesEx({center.x - s * 0.48f, center.y - s * 0.38f, s * 0.42f, s * 0.76f}, 2.4f, color);
      DrawRectangleLinesEx({center.x + s * 0.06f, center.y - s * 0.38f, s * 0.42f, s * 0.76f}, 2.4f, color);
      DrawLineEx({center.x, center.y - s * 0.36f}, {center.x, center.y + s * 0.36f}, 2.2f, color);
      break;
    case Icon::Back:
      DrawLineEx({center.x + s * 0.38f, center.y}, {center.x - s * 0.36f, center.y}, 3.2f, color);
      DrawTriangle({center.x - s * 0.38f, center.y}, {center.x - s * 0.05f, center.y - s * 0.32f},
                   {center.x - s * 0.05f, center.y + s * 0.32f}, color);
      break;
    case Icon::Reset:
      DrawCircleLines(static_cast<int>(center.x), static_cast<int>(center.y), s * 0.42f, color);
      DrawTriangle({center.x + s * 0.16f, center.y - s * 0.52f}, {center.x + s * 0.52f, center.y - s * 0.38f},
                   {center.x + s * 0.22f, center.y - s * 0.18f}, color);
      break;
    case Icon::Home:
      DrawTriangle({center.x - s * 0.52f, center.y - s * 0.02f}, {center.x, center.y - s * 0.48f},
                   {center.x + s * 0.52f, center.y - s * 0.02f}, color);
      DrawRectangleRec({center.x - s * 0.34f, center.y - s * 0.02f, s * 0.68f, s * 0.46f}, color);
      break;
    case Icon::Next:
      DrawLineEx({center.x - s * 0.38f, center.y}, {center.x + s * 0.36f, center.y}, 3.2f, color);
      DrawTriangle({center.x + s * 0.38f, center.y}, {center.x + s * 0.05f, center.y - s * 0.32f},
                   {center.x + s * 0.05f, center.y + s * 0.32f}, color);
      break;
    case Icon::Trash:
      DrawRectangleLinesEx({center.x - s * 0.32f, center.y - s * 0.20f, s * 0.64f, s * 0.58f}, 2.4f, color);
      DrawLineEx({center.x - s * 0.42f, center.y - s * 0.32f}, {center.x + s * 0.42f, center.y - s * 0.32f}, 2.4f, color);
      DrawLineEx({center.x - s * 0.18f, center.y - s * 0.42f}, {center.x + s * 0.18f, center.y - s * 0.42f}, 2.4f, color);
      break;
    case Icon::Plus:
      DrawLineEx({center.x - s * 0.38f, center.y}, {center.x + s * 0.38f, center.y}, 3.2f, color);
      DrawLineEx({center.x, center.y - s * 0.38f}, {center.x, center.y + s * 0.38f}, 3.2f, color);
      break;
    case Icon::Minus:
      DrawLineEx({center.x - s * 0.38f, center.y}, {center.x + s * 0.38f, center.y}, 3.2f, color);
      break;
    case Icon::None:
      break;
  }
}

void App::DrawTextAt(const std::string& text, Vector2 pos, float size, Color color) {
  DrawTextEx(font_, text.c_str(), pos, size, 1.0f, color);
}

void App::DrawTextCentered(const std::string& text, Rectangle rect, float size, Color color) {
  Vector2 measure = MeasureTextEx(font_, text.c_str(), size, 1.0f);
  DrawTextEx(font_, text.c_str(), {rect.x + (rect.width - measure.x) * 0.5f, rect.y + (rect.height - measure.y) * 0.5f},
             size, 1.0f, color);
}

void App::DrawTextRight(const std::string& text, Vector2 pos, float size, Color color) {
  Vector2 measure = MeasureTextEx(font_, text.c_str(), size, 1.0f);
  DrawTextEx(font_, text.c_str(), {pos.x - measure.x, pos.y}, size, 1.0f, color);
}

void App::DrawPolyline(const std::vector<Vector2>& path, Color color, float thickness, float progress) {
  if (path.size() < 2) return;
  float total = PathLength(path);
  if (total <= 0.001f) return;
  float target = total * Clamp01(progress);
  float drawn = 0.0f;
  Vector2 lastDrawn = path.front();
  DrawCircleV(lastDrawn, thickness * 0.5f, color);

  for (size_t i = 1; i < path.size(); ++i) {
    Vector2 a = path[i - 1];
    Vector2 b = path[i];
    float len = Distance(a, b);
    if (len <= 0.001f) continue;
    if (drawn >= target) break;
    float available = target - drawn;
    Vector2 end = b;
    if (available < len) {
      end = Lerp(a, b, available / len);
    }
    DrawLineEx(a, end, thickness, color);
    DrawCircleV(a, thickness * 0.5f, color);
    DrawCircleV(end, thickness * 0.5f, color);
    lastDrawn = end;
    drawn += len;
    if (available < len) break;
  }
  DrawCircleV(lastDrawn, thickness * 0.5f, color);
}

void App::DrawStar(Vector2 center, float radius, Color color) {
  Vector2 points[10];
  for (int i = 0; i < 10; ++i) {
    float r = (i % 2 == 0) ? radius : radius * 0.46f;
    float a = -PI * 0.5f + static_cast<float>(i) * PI / 5.0f;
    points[i] = {center.x + std::cos(a) * r, center.y + std::sin(a) * r};
  }
  for (int i = 0; i < 10; ++i) {
    DrawTriangle(center, points[i], points[(i + 1) % 10], color);
  }
}

void App::DrawStars(Vector2 start, int count, float radius) {
  for (int i = 0; i < 3; ++i) {
    Color color = i < count ? Hex(0xf1b94f) : Fade(muted_, 0.22f);
    DrawStar({start.x + i * radius * 2.6f, start.y}, radius, color);
  }
}

}  // namespace

int main(int argc, char** argv) {
  EnableOptionalConsole(argc, argv);
  App app;
  app.Run();
  return 0;
}
