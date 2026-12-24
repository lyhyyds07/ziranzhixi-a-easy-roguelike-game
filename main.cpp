// ============================================================
//  自然之息 —— 程序设计期末项目
//  控制台 roguelike：节点式分支地图 + 骰子检定 + 多结局
//
//  作者：YEBING
//  版权：Copyright (c) 2026 YEBING. All rights reserved.
//  说明：本源码为课程作业原创作品。未经作者书面许可，禁止复制、
//        传播、改编或用于商业用途；引用或转载须保留本声明。
//  水印：ZRZ-YEBING-2026-7F3A9C2D
//  编译： g++ -std=c++17 -finput-charset=UTF-8 -O2 -static main.cpp version.o -o ziranzhixi.exe
// ============================================================
#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <random>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <cstdio>
#include <chrono>
#include <windows.h>

using namespace std;

// ------------------------------------------------------------
// UI 核心：输出改为帧缓冲，屏幕分三块
//   左上：正文（可滚动）   右侧：珍宝详情   底部：状态栏
// ------------------------------------------------------------
struct Player;                       // 前向声明
static Player* g_player = nullptr;

static vector<string> g_log;
static string g_cur;
static HANDLE g_hOut = nullptr;
static int g_W = 110, g_H = 34;

// {看不懂} AI 把 cout 的输出接管到了自定义缓冲区。
// 查了资料才明白：streambuf 是 iostream 的底层缓冲接口，
// 重写 overflow / xsputn 就能拦下所有 cout << 的内容，
// 于是不用改上百处输出语句，也能先存起来再整屏重绘。
class LogBuf : public streambuf {
protected:
    int overflow(int c) override {
        if (c != EOF) {
            char ch = (char)c;
            if (ch == '\n') { g_log.push_back(g_cur); g_cur.clear(); }
            else g_cur.push_back(ch);
        }
        return c;
    }
    streamsize xsputn(const char* s, streamsize n) override {
        for (streamsize i = 0; i < n; ++i) overflow((unsigned char)s[i]);
        return n;
    }
};
static LogBuf g_logbuf;

static void renderFrame();
static void uiInit();
static void uiPrompt(const string& text);
static void rawAt(int x, int y, const string& s);

// ============================================================
// 代码标注说明（对应交付物 4）
//   // {AI生成}   这段代码是 AI 直接给出的
//   // {我修改}   我指出了问题 / 我改了这里
//   // {看不懂}   AI 用了我不熟悉的写法，已让 AI 解释并补注
//   // {我想要的} 这段来自我的设计文档 / 我的要求
// ============================================================
// ------------------------------------------------------------
// 基础工具
// ------------------------------------------------------------
static mt19937 g_rng;

static void initRng() {
    g_rng.seed((unsigned)chrono::steady_clock::now().time_since_epoch().count());
}
// {AI生成} 随机数工具：均匀分布封装，后续所有概率都走它
static int rnd(int n) {
    if (n <= 0) return 0;
    uniform_int_distribution<int> d(0, n - 1);
    return d(g_rng);
}
static bool chance(int percent) { return rnd(100) < percent; }

static void cls() {
    g_log.clear();
    g_cur.clear();
    if (g_hOut) renderFrame();
}

// 只清空当前页内容，不立刻重绘（下一次渲染时显示新页）
static void newPage() {
    g_log.clear();
    g_cur.clear();
}

// 节点页眉，例如：── 第二层 · 步 3 / 5 · 遭遇 ──
static void pageHeader(const string& text) {
    cout << "── " << text << " ──\n\n";
}

static void show(const string& text) {
    size_t start = 0;
    while (true) {
        size_t pos = text.find('\n', start);
        string part = text.substr(start, pos == string::npos ? string::npos : pos - start);
        cout << "  " << part << "\n";
        if (pos == string::npos) break;
        start = pos + 1;
    }
}
static void gap() { cout << "\n"; }
static void rule(const string& t) { cout << "\n  ---- " << t << " ----\n"; }

// {我修改} 同上，读回车也要防输入结束
static void pauseKey() {
    renderFrame();
    static bool bot = getenv("ZRZ_BOT") != nullptr;
    if (bot) return;
    uiPrompt("  （回车继续）");
    string s;
    if (!getline(cin, s)) exit(0);
}

static int ask(const vector<string>& opts) {
    for (size_t i = 0; i < opts.size(); ++i) {
        cout << "  " << (i + 1) << ") " << opts[i] << "\n";
    }

    // 开发用机器人策略：ZRZ_BOT=1 时按启发式自动选择（用于平衡测试）
    static bool bot = getenv("ZRZ_BOT") != nullptr;
    if (bot) {
        static int tick = 0;
        auto find = [&](const char* k) {
            for (size_t i = 0; i < opts.size(); ++i)
                if (opts[i].find(k) != string::npos) return (int)i;
            return -1;
        };
        int pick = 0;
        int atk = find("攻击");
        int blk = find("格挡");
        int rush = find("强攻");
        if (atk >= 0 && blk >= 0) {
            pick = ((tick++ % 2) == 0) ? blk : atk;   // 一守一攻
        } else if (rush >= 0) {
            pick = rush;
        } else if (find("屏息") >= 0) {
            int br = find("呼吸");
            bool breatheLocked = (br >= 0 && opts[br].find("（") != string::npos);
            pick = (br >= 0 && !breatheLocked) ? br : find("屏息");
            if (pick < 0) pick = 0;
        } else if (find("冥想") >= 0 && find("遭遇") >= 0) {
            pick = find("冥想");
        } else if (find("洗掉") >= 0) {
            pick = 1;                                  // 不洗，省伤
        } else {
            pick = 0;
        }
        renderFrame();
        uiPrompt("  > ");
        cout << "（机器人选择 " << (pick + 1) << "）\n";
        return pick;
    }

    renderFrame();
    uiPrompt("  > ");
    string s;
    // {我修改} 原实现遇到输入结束会无限递归（栈溢出，退出码 -1073741571），
    // 这里改为：读不到就直接退出
    if (!getline(cin, s)) exit(0);
    int n = atoi(s.c_str());
    if (n >= 1 && n <= (int)opts.size()) return n - 1;
    cout << "  这里没有这个选项。\n";
    return ask(opts);
}

// ------------------------------------------------------------
// 玩家
// ------------------------------------------------------------
struct Fx {
    enum Kind {
        NONE, HP, MAXHP, TREASURE, TREASURE_ACTIVE, INFO, MERCY, SEVER,
        LETTER, ASH, CHECKMOD, SLOT, FIFTH, DISCARD_TREASURE, HEAL_FULL,
        HP_TO_ONE, UNOPENED, INFO_BOSS
    };
    Kind kind = NONE;
    int a = 0;
};

// {我想要的} 这里的字段全部来自《战斗与掉落设计》：
// 伤 / 攻 / 势 / 年轮 / 慈 / 断 / 珍宝槽 / 行囊
struct Player {
    int hp = 20, hpMax = 20;
    int atk = 2;
    int def = 0;
    int diceCount = 2, diceFaces = 6;
    int momentum = 0;          // 势，上限 5
    int checkMod = 0;          // 检定修正
    int rings = 0;             // 年轮
    int mercy = 0, sever = 0;  // 记痕：慈 / 断
    int slots = 5;             // 珍宝槽
    int sceneDcMod = 0;        // 幻视「迷途」
    bool hasLetter = false;    // 古老密信
    bool hasAsh = false;       // 古老灰烬
    bool unopenedLetter = false; // 暗记「未启之信」
    bool fifthOpen = false;
    bool hasSeed = false;      // 未息之种（一次性保命）
    bool stashDice = false;    // 空骰囊
    bool keepBlock = false;    // 苔石护符
    bool echoRoot = false;     // 回响根须
    bool pouchDice = false;    // 抛骰袋
    bool forcedEnvelope = false; // 未寄出的信
    vector<int> treasures;     // 珍宝 id
    vector<int> bag;           // 行囊：特殊道具 id
    vector<int> stashedDice;   // 空骰囊里的骰面
};

// ------------------------------------------------------------
// 敌人
// ------------------------------------------------------------
struct Intent {
    string label;
    int dmg = 0;
    int armor = 0;
    int bind = 0;
    int corrode = 0;
    int weight = 100;
};

struct EnemyDef {
    string name;
    int layer = 1;
    int hp = 10;
    int arm = 0;
    bool trash = true;      // 检定式
    bool elite = false;
    bool boss = false;
    int atk = 0;            // 杂兵攻击
    int dc = 0;             // 杂兵 DC
    string intro;           // 出场文案（一句）
    string death;           // 击倒文案
    vector<Intent> p1, p2;  // 骰池战的意图表
};

// ------------------------------------------------------------
// 珍宝 / 特殊道具
// ------------------------------------------------------------
struct TreasureDef {
    string name;
    bool active = false;   // 主动 / 被动
    int rarity = 1;        // 1 普通 2 稀有 3 史诗
    int fromLayer = 1;     // 最早出现层
    string desc;
};

struct SpecialDef {
    string name;
    string desc;
};

// ------------------------------------------------------------
// 节点与地图
// ------------------------------------------------------------
enum class NT { Trash, Med, Treasure, Mirage, Boss };

struct Step {
    vector<NT> branches;   // 1 个或 2 个
};

struct Level {
    int index = 1;
    vector<Step> steps;
    bool reveal = false;
};

// ------------------------------------------------------------
// 事件
// ------------------------------------------------------------
struct EvOpt {
    string label;
    bool check = false;
    int dc = 0;
    int tactic = 0;
    vector<Fx> ok, fail;
    string okText, failText;
    int needItem = 0;      // 1 密信 2 灰烬
    string reqText;
};

struct EvDef {
    string id, name;
    vector<int> layers;    // 1..4；-1 幻境专用；0 通用
    int weight = 5;
    bool once = true;
    string tags;
    string show_;
    vector<EvOpt> opts;
};

// 全局内容表（build 时填充）
static vector<EnemyDef> g_trash, g_elite, g_boss;
static vector<TreasureDef> g_treasures;
static vector<SpecialDef> g_specials;
static vector<EvDef> g_events;
static vector<Intent> g_maidenP2;   // 母树二阶段备用

// ------------------------------------------------------------
// 内容：珍宝
// ------------------------------------------------------------
// {AI生成} 珍宝表：把设计文档里的 12 件珍宝翻译成结构体数组
static void buildTreasures() {
    g_treasures = {
        {"护枝", false, 1, 1, "入场获得 2 点格挡；检定式中首回合受伤 −2"},
        {"断刃残片", false, 1, 1, "每场战斗首次攻击伤害 +2"},
        {"腐叶护符", false, 1, 1, "敌人攻击值 −1"},
        {"苔甲", false, 2, 2, "每回合第一次受到的伤害 −1"},
        {"灵息石", false, 2, 2, "完美格挡时额外 +1 势"},
        {"双生骰", false, 3, 3, "骰池 +1 颗；检定式中检定修正 +2"},
        {"回息苔", true, 1, 1, "每场一次，消耗 1 骰：恢复 6 点伤"},
        {"刺藤标", true, 2, 2, "每场一次，消耗 1 骰：本回合攻击伤害 +3"},
        {"灼心木", true, 2, 2, "每场一次，消耗 1 骰：敌 6 点无视护甲伤害"},
        {"荆棘之刺", true, 2, 2, "每场一次，消耗 1 骰：本回合敌人攻击时反伤 4"},
        {"重掷符", true, 3, 3, "每场一次，自由动作：重掷全部骰子"},
        {"缚影绳", true, 3, 3, "每场一次，消耗 1 骰：取消敌人本回合意图"},
        // —— 以下为扩充的被动珍宝 ——
        {"苔甲片", false, 1, 1, "骰池战每次格挡 +2；检定式稳守时受伤再 −2"},
        {"露水袋", false, 1, 1, "每场战斗胜利后额外恢复 2 点伤"},
        {"硬刺藤", false, 1, 2, "检定式：自然 1 不再额外受到伤害"},
        {"静息草", false, 2, 2, "每场战斗开始时恢复 2 点伤"},
        {"回音铃", false, 2, 2, "事件检定 +1"},
        {"轻羽", false, 3, 3, "骰池骰面 +1（2d6 → 2d7）"},
        {"年轮刻痕", false, 3, 3, "每场战斗胜利额外获得 1 点年轮"},
        {"石苔披风", false, 3, 3, "最大伤 +4"},
    };
}

static void buildSpecials() {
    g_specials = {
        {"未寄出的信", "下一次冥想节点必定是「信封」事件"},
        {"空骰囊", "每场战斗结束可存 1 颗未消耗骰面（上限 3），下场加入骰池"},
        {"苔石护符", "回合结束时格挡保留 2 点"},
        {"回响根须", "每次完美格挡额外恢复 1 点伤"},
        {"换命契", "最大伤 −5，珍宝槽 +1"},
        {"未息之种", "死亡时保留 1 点伤并消失（每局一次）"},
        {"抛骰袋", "骰池 +1 颗，但骰面变为 d4"},
    };
}

// ------------------------------------------------------------
// 内容：敌人
// ------------------------------------------------------------
// {AI生成} 敌人表：12 杂兵 + 5 精英 + 2 恶敌，数值照抄设计文档
static void buildEnemies() {
    g_trash.clear();
    auto add = [](int layer, string name, int hp, int arm, int atk, int dc,
                  string intro, string death) {
        EnemyDef e;
        e.name = name; e.layer = layer; e.hp = hp; e.arm = arm;
        e.trash = true; e.atk = atk; e.dc = dc;
        e.intro = intro; e.death = death;
        g_trash.push_back(e);
    };
    // 一层
    add(1, "腐叶行者", 8, 0, 3, 11,
        "一丛落叶站起来了。它记得自己曾经是人。", "它重新趴回地面，变回一堆叶子。");
    add(1, "根须巨鼠", 8, 0, 4, 11,
        "泥里有东西在挖洞。挖的方向是你。", "它钻进土里，留下一截没断干净的尾巴。");
    add(1, "荆棘傀儡", 9, 1, 3, 12,
        "它身上插满了别人的东西。它自己也是一样东西。", "骨架散了。插在上面的东西落了一地。");
    // 二层
    add(2, "雾苔鼓蛙", 10, 0, 4, 12,
        "雾里有人在打鼓，一下，一下。走近才听出那不是鼓。", "它鼓起来，又瘪下去，不动了。");
    add(2, "蚀骨鸦", 9, 0, 5, 13,
        "鸦群落在树上，一只都没有叫。它们在等。", "鸦群散开。有一只没有走。");
    add(2, "陷泥藤", 12, 1, 4, 12,
        "脚下的泥变软了。它一直在等你自己踩进来。", "藤蔓松开，缩回泥里。");
    // 三层
    add(3, "晶簇蜂", 12, 0, 5, 13,
        "空气里有细碎的响声，像有人在数零钱。", "碎晶落了一地，很快就不亮了。");
    add(3, "石苔蜥", 10, 1, 4, 13,
        "石头里伸出一条舌头，舔了一下空气。", "它缩回石头里，石头合上了。");
    add(3, "枯枝猎犬", 15, 2, 5, 14,
        "枯枝动了。它不是树枝，它有膝。", "它跪下去，像一根终于断掉的枝条。");
    // 四层
    add(4, "根域疣猪", 12, 1, 6, 14,
        "土坡动了，原来是一头猪。它身上的根还没断干净。", "它倒进土里，土开始慢慢把它收回去。");
    add(4, "腐心侍从", 12, 1, 6, 14,
        "一具身体在跪着走。它捧着自己的胸口，像捧着一件要交出去的东西。", "它把胸口放下了。它终于直起了腰。");
    add(4, "荆棘行者", 15, 2, 5, 14,
        "它走过来的时候，身上的刺先在动。", "刺一根一根倒伏下去，像收起了旗。");

    g_elite.clear();
    auto addElite = [](int layer, string name, int hp, int arm, vector<Intent> p1, string intro, string death) {
        EnemyDef e;
        e.name = name; e.layer = layer; e.hp = hp; e.arm = arm;
        e.trash = false; e.elite = true;
        e.intro = intro; e.death = death; e.p1 = p1;
        g_elite.push_back(e);
    };
    addElite(1, "苔衣守林人", 12, 1,
        {{"横扫", 4, 0, 0, 0, 60}, {"凝甲", 0, 2, 0, 0, 40}},
        "一个人站在树影里，穿着苔。他抬手的动作，像在打招呼，也像在拦路。",
        "他把苔摘下来，盖在你身上。");
    addElite(2, "沼心守尸者", 15, 1,
        {{"重压", 5, 0, 0, 0, 50}, {"缠绕", 4, 0, 1, 0, 30}, {"凝甲", 0, 3, 0, 0, 20}},
        "它蹲在沼心，怀里抱着一具比它小的身体，正一下一下地拍。",
        "它终于把怀里那具身体放下了，然后走开。");
    addElite(3, "苔甲泰坦", 18, 2,
        {{"重压", 6, 0, 0, 0, 45}, {"凝甲", 0, 4, 0, 0, 35}, {"缠绕", 5, 0, 1, 0, 20}},
        "整片石苔站了起来。它每走一步，回廊就短一段。",
        "石苔退回墙上，像什么都没发生过。");
    addElite(3, "锥晶守望者", 16, 1,
        {{"穿刺", 5, 0, 0, 2, 40}, {"尖啸", 6, 0, 0, 0, 30}, {"凝甲", 0, 3, 0, 0, 30}},
        "晶簇里有一张脸。它不看你，它看你身后的方向。",
        "晶簇碎了一地。每一片里都有一只眼睛在闭上。");
    addElite(4, "母树之触", 22, 2,
        {{"根腐", 7, 0, 0, 2, 40}, {"缠绕", 6, 0, 1, 0, 35}, {"凝甲", 0, 5, 0, 0, 25}},
        "树根从土里抬起来，抬到和你一样高，然后张开。",
        "根缩回土里。土把洞合上。");

    g_boss.clear();
    {
        EnemyDef e;
        e.name = "腐根之喉"; e.layer = 2; e.hp = 22; e.arm = 1;
        e.trash = false; e.boss = true;
        e.intro = "沼泽中央鼓起来一块，像有什么在下面呼吸。\n"
                  "泥水从它身上滑下去，露出交错的根——那些根不是缠在一起，是一圈一圈长成的，中间留着一条缝。\n"
                  "缝张开了。你听见的不是咆哮，是水被吸进去的声音。";
        e.death = "它沉回泥里。泥面平了，像从来没有鼓起过。\n"
                  "你站在那块平地上，听见很远的地方有人接着数数。数到七，又停了。";
        e.p1 = {{"重击", 7, 0, 0, 0, 55}, {"缠绕", 5, 0, 1, 0, 30}, {"凝甲", 0, 4, 0, 0, 15}};
        g_boss.push_back(e);
    }
    {
        EnemyDef e;
        e.name = "息之母树"; e.layer = 4; e.hp = 30; e.arm = 2;
        e.trash = false; e.boss = true;
        e.intro = "根域的尽头没有路，只有一棵树。\n"
                  "它太大了，大到你的眼睛拒绝把它当成一棵树。\n"
                  "它的树皮上有很多道旧痕，形状像手掌按上去留下的。\n"
                  "你走近的时候，那些痕迹同时收了一下——像被惊动的呼吸。";
        e.death = "它倒下去的时候没有声音，只有土在动。\n"
                  "最后鼓起来的一下，很轻，像叹了一口气。\n"
                  "你回头看根域，第一次觉得这片林子是可以走完的。";
        e.p1 = {{"横扫", 6, 0, 0, 0, 40}, {"落枝", 7, 0, 0, 0, 40}, {"凝甲", 0, 5, 0, 0, 20}};
        e.p2 = {{"根腐", 8, 0, 0, 2, 40}, {"棘刺", 6, 0, 1, 0, 30}, {"凋落", 9, 0, 0, 0, 20}, {"凝甲", 0, 5, 0, 0, 10}};
        g_boss.push_back(e);
    }
}

// ------------------------------------------------------------
// 内容：冥想事件
// ------------------------------------------------------------
static Fx FX(Fx::Kind k, int a = 0) { Fx f; f.kind = k; f.a = a; return f; }

static EvOpt O(const string& label, const vector<Fx>& ok, const string& okText = "") {
    EvOpt o;
    o.label = label; o.ok = ok; o.okText = okText;
    return o;
}
static EvOpt C(const string& label, int dc, const vector<Fx>& ok, const string& okText,
               const vector<Fx>& fail, const string& failText) {
    EvOpt o;
    o.label = label; o.check = true; o.dc = dc;
    o.ok = ok; o.fail = fail; o.okText = okText; o.failText = failText;
    return o;
}
static EvDef EV(const string& id, const string& name, vector<int> layers, int w, bool once,
                const string& tags, const string& text, vector<EvOpt> opts) {
    EvDef e;
    e.id = id; e.name = name; e.layers = layers; e.weight = w; e.once = once;
    e.tags = tags; e.show_ = text; e.opts = opts;
    return e;
}

// {AI生成} 事件表：23 个事件的文案与效果分支，由设计文档批量翻译
static void buildEvents() {
    g_events.clear();

    // {我想要的} 信封做成两段式（拆开后再决定烧不烧空信封），
    // 是我为了让「密信 + 灰烬」能同时拿到、从而开启真结局而加的设计
    g_events.push_back(EV("E01", "信封", {1}, 10, true, "剧情",
        "一片枯叶落在脚边，叶脉里嵌着一角纸。\n"
        "你抽出来，是一只湿信封。封口没有胶，只有一圈细密的针脚。\n"
        "林子深处有人在慢慢数数。数到七，就停了。",
        {
            O("拆开信封", {FX(Fx::LETTER)},
              "信纸是干的。上面只有一行字，是你自己的笔迹：\n"
              "「不要把第五层的门关上。」\n"
              "抬头时，四周的树比刚才近了一些。"),
            O("把信封烧掉", {FX(Fx::ASH)},
              "烧完没有灰。掌心里是一小撮温热、发亮的碎屑。\n"
              "你收好它的时候，听见很轻的一声——像有人隔着很远的雾，说了一句话。"),
            O("放回原处，离开", {FX(Fx::UNOPENED)},
              "你把信封放回枯叶下面，把叶子重新盖好。\n"
              "走出十几步，身后有纸张翻动的声响。你没有回头。"),
        }));

    g_events.push_back(EV("E02", "湿润的苔石", {1, 2}, 6, false, "回复/风险",
        "一块苔石横在路中间，表面在渗水。\n"
        "水迹往下淌，可这一段地面没有坡度——水是从石头内部渗出来的。\n"
        "石头在极缓慢地起伏。像在呼吸。",
        {
            C("摸上去", 11, {FX(Fx::HP, 4)},
              "指尖一凉，然后是一股温热的湿意顺着手臂往上爬。\n你后颈的旧伤忽然不疼了。",
              {FX(Fx::HP, -3)},
              "苔藓下面不是石头，是一层薄薄的、温热的壳。\n"
              "壳碎了。手腕上多了一圈细小的红点，像被什么数过。"),
            O("从旁边绕过去", {}, "你贴着另一侧的树根走过去。身后的渗水声停了一拍，又继续。"),
        }));

    g_events.push_back(EV("E03", "林间低语", {1}, 6, true, "情报/风险",
        "雾里有人在说话，声音很近，像贴着后颈。\n"
        "你一停，它也停；你走，它跟着走。\n"
        "它用的语速你完全听得懂，可你一个字也记不住。",
        {
            O("停下来听", {FX(Fx::INFO)},
              "你闭上眼，努力记住一个词——三个音节，念出来像一个人的名字。\n"
              "睁眼时，周围忽然清楚了：哪片林子后面有光，哪片没有。"),
            C("回应它", 12, {FX(Fx::TREASURE)},
              "你开口，声音比自己预想的低。雾安静了一瞬。\n"
              "然后有什么东西被推到脚边——不像礼物，更像「它不要了」。",
              {FX(Fx::HP, -4)},
              "你开口，雾立刻停了。不是安静，是雾在听。\n"
              "它贴上来，一点一点把你说的字从嘴里拿回去。"),
            O("捂住耳朵往前走", {FX(Fx::HP, 1)}, "直到雾变薄，你才松开手。耳道里只有自己的心跳。"),
        }));

    g_events.push_back(EV("E04", "落枝", {1, 2}, 5, false, "战利/风险",
        "一根断枝横在道上，断口很新，木芯还是白的。\n"
        "断法不对：纤维是向外翻的，像被从里面撑开。",
        {
            C("把它搬开", 10, {FX(Fx::HP, 3)},
              "你抬起断枝，它比看上去沉得多。放下的时候，肩背忽然松了。",
              {FX(Fx::HP, -2)},
              "断枝抬到一半，从里面滚出来几粒湿的东西。\n你的手指开始发麻，从指尖一直到肘弯。"),
            O("掰下一截枝条", {FX(Fx::TREASURE)},
              "木芯里嵌着一枚发亮的小东西，像琥珀。\n里面封着一根极细的线——那不是植物该有的东西。"),
        }));

    g_events.push_back(EV("E05", "求助者", {1}, 5, true, "记痕/战利",
        "一个人蹲在树根之间，背对着你。\n"
        "听见脚步声他就说话了，但没有回头：\n"
        "「你也是从下面上来的吗？」",
        {
            O("扶他起来", {FX(Fx::HP, -2), FX(Fx::MERCY, 1), FX(Fx::TREASURE)},
              "他轻得像空的。说了声谢谢，声音从离你很远的地方传来。\n"
              "等你低头再看，只剩一件叠得很整齐的泥衣服，和衣服上放着的东西。"),
            O("先谈条件", {FX(Fx::SEVER, 1), FX(Fx::TREASURE)},
              "你说，帮忙可以，得拿东西来换。他终于回头。\n"
              "你不确定自己看见了什么。总之你很快拿到了东西，也很快走开了。"),
            O("走开", {}, "你从他身边走过去。走出十几步你回头——那里已经没有东西了。"),
        }));

    g_events.push_back(EV("E06", "沉没的碑", {2}, 6, true, "成长/风险",
        "半块石碑斜插在沼泽里，碑面朝上，泡在水里。\n"
        "你认得这些字，但你不认识这门语言。\n"
        "水面映出来的碑文，比石头上的多一行。",
        {
            C("把它念出来", 13, {FX(Fx::CHECKMOD, 1)},
              "念到第三句，凹痕里渗出水来。水往上流，流进你嘴里。\n"
              "脑子里有什么东西对齐了，像一扇很久没开的门被推开一条缝。",
              {FX(Fx::MAXHP, -2)},
              "你念到一半就念不下去了——碑文在你念的同时开始变化。\n"
              "你已经比原来少了一点什么，但你摸不到具体是哪里。"),
            O("绕开", {}, "你绕开它。走出很远，你发现自己还在心里接着念那第三句。"),
        }));

    g_events.push_back(EV("E07", "沼气泡", {2}, 7, false, "回复/风险",
        "泥汤里冒出一串泡。浮到水面不破，就那么浮着，慢慢转。\n"
        "泡里面有东西在动，很小，像有人在里面翻页。",
        {
            O("凑近去闻", {FX(Fx::HP, 3)},
              "鼻尖几乎碰到水面。泡里那口气闻起来像雨后的第一口空气。\n"
              "你吸了一口。胸口先凉，然后暖起来。"),
            C("用指尖戳破", 12, {FX(Fx::TREASURE)},
              "泡破了，水面下浮起一枚亮的东西，像被泡了很久的硬币。",
              {FX(Fx::HP, -3)},
              "破的时候没有声音，但有东西从水里弹起来，擦过你的脸。\n你摸了一把，手上是温的。"),
        }));

    g_events.push_back(EV("E08", "溺者之手", {2}, 5, true, "记痕",
        "泥水里有只手，五指张开，指尖朝上，不动。\n"
        "它太干净了。在这样的泥里，它白得像刚摘下来。\n"
        "可水面绕着它流，像绕开一块石头。",
        {
            O("拉它一把", {FX(Fx::HP, -3), FX(Fx::MERCY, 1), FX(Fx::TREASURE)},
              "很凉，比你想象的更小，小得像孩子的手。\n"
              "往上拉的时候，泥底下有另一只手抓住了你的手腕。然后是第三只，第四只。"),
            O("踩下去", {FX(Fx::HP, 2), FX(Fx::SEVER, 1)},
              "它陷下去，没有挣扎，也没有声音。脚底下变得很结实。\n"
              "走了两步你才意识到，刚才那一段，你是在一座桥上走。"),
            O("无视", {}, "那只手还在那里，指尖朝上。你走了很远，回头时它还在。"),
        }));

    g_events.push_back(EV("E09", "雾中灯", {2}, 5, true, "情报/战利",
        "雾里有一盏灯，离地半人高，没有人提。\n"
        "你走它就走，你停它就停——始终是那一段距离。\n"
        "光是冷的。可雾在光里显得很暖。",
        {
            O("跟上它", {FX(Fx::INFO), FX(Fx::HP, -1)},
              "它带了一条你不认识的路——比主路短，也比主路安静。\n"
              "走到最后，它散成光尘落进你眼睛里。你忽然知道了这一层剩下的形状。"),
            O("把灯掐灭", {FX(Fx::TREASURE_ACTIVE), FX(Fx::SEVER, 1)},
              "灯芯里没有油，只有一团比雾更稠的东西。\n它在你指间挣扎了一下，熄灭了。熄灭的地方掉下来一样东西，是暖的。"),
        }));

    EvOpt wind = O("割开", {}, "");
    wind.check = true; wind.dc = 12; wind.tactic = 0;
    wind.ok = {FX(Fx::HP, 2)};
    wind.fail = {FX(Fx::HP, -3)};
    wind.okText = "断口渗出的汁液是温的。缠得最紧的那一圈松开时，脚踝上留了一圈浅印。";
    wind.failText = "刀滑了。藤没有断，只是收紧，掐在你刚好能忍住的地方。";
    EvOpt ash = O("用灰烬焚烧", {FX(Fx::HP, 4)},
                  "藤没有烧起来。它们只是把手松开，然后往另一个方向退走，退的时候有点赶。\n"
                  "你忽然明白，那封信不是写给你的。");
    ash.needItem = 2;
    ash.reqText = "（需要持有古老灰烬）";
    g_events.push_back(EV("E10", "缠足藤", {2, 3}, 6, false, "风险",
        "雾散了一点，你才发现脚踝上早就缠满了藤。\n"
        "它们不紧，松垮地围着你，像一件别人替你穿上的衣服。\n"
        "你每走一步，它们就调整一次松紧。很体贴，很耐心。",
        {wind, ash, O("从空隙里走出去", {}, "它们顺着小腿滑下去，像在道别。")}));

    g_events.push_back(EV("E11", "无面石像", {3}, 6, true, "代价/成长",
        "回廊尽头立着一尊石像，有人高，披着苔。\n"
        "它的脸被抹平了——不是风化，是用某种很细的工具一点一点抹平的。\n"
        "它手里托着一只空盘，盘底刻着两个字：等价。",
        {
            O("把手按在盘上", {FX(Fx::HP, -5), FX(Fx::SLOT, 1)},
              "按到指骨发出声音。那张没有脸的脸转向你。\n"
              "有什么东西从你身上被取走，空出来的地方很快被别的东西填满。"),
            C("触摸它的手", 14, {FX(Fx::TREASURE)},
              "石头是温的，像刚被握过。指尖陷下去一点，露出一小块凹槽。\n里面有东西，像是早就知道你会来取。",
              {FX(Fx::MAXHP, -3)},
              "它反手扣住了你的手腕。没有声音，没有对抗。\n你抽回来的，是你的手，只是少了点什么。"),
            O("离开", {}, "你绕过它。身后传来石头挪动的声音，只挪动了一下。没有追。"),
        }));

    g_events.push_back(EV("E12", "断桥", {3}, 6, true, "风险",
        "桥断了，断得很整齐，像被一刀切开。\n"
        "断口下面不是深渊，是另一座桥——同样的石头，同样的断口，只是方向朝上。",
        {
            C("助跑跳过去", 14, {FX(Fx::TREASURE)},
              "落地时鞋底没有声音——桥好像把你的重量接住，又立刻还给了你。",
              {FX(Fx::HP, -6)},
              "在空中的时间比预想的长——足够你想清楚一件事：那座朝上的桥不是倒影。"),
            O("绕路（弃置 1 件珍宝）", {FX(Fx::DISCARD_TREASURE)},
              "你把身上一件东西留在桥头。这是过路费，也是给那座桥的见面礼。"),
            O("原路折返", {}, "什么也没有发生。你后来总觉得，那是它给你的最后一次机会。"),
        }));

    g_events.push_back(EV("E13", "石缝里的眼", {3}, 5, true, "情报/风险",
        "石缝里有东西在看你。\n"
        "不是眼睛——你找过，缝里什么也没有。\n"
        "但你移开视线之后，那「被看着」的感觉会跟过来。",
        {
            C("盯住石缝", 13, {FX(Fx::INFO_BOSS)},
              "你盯住它，不眨眼。很久以后你确定了一件事：\n它看见的是一个完整的、会死的你，并且记住了形状。",
              {FX(Fx::MAXHP, -1)},
              "它比你更有耐心。你先眨眼了。\n眨眼那一瞬，你听见自己的名字被念了一遍——只有一个音节是对的。"),
            O("用湿泥塞住", {FX(Fx::HP, 2)},
              "塞完，泥里传来一声很轻的、满意的叹气。你不确定那算不算好事。"),
        }));

    g_events.push_back(EV("E14", "苔下藏书", {3}, 5, true, "情报",
        "苔藓下面压着一本书，纸已经涨了，但还能翻。\n"
        "书页上不是字，是图：一张地图，画的是这座林子的路径。\n"
        "图上每一个节点旁边都用极小的字写着日期——全是接下来的日子。",
        {
            O("把书抽出来", {FX(Fx::INFO)},
              "翻到最后一页，图上多出一条线：从你现在的位置，一直连到林子最深处。\n线的旁边写着你的名字。"),
            O("不去碰", {}, "走出很远，你有一瞬间后悔。这个念头持续了大概三步。"),
        }));

    g_events.push_back(EV("E15", "饥饿的根", {3, 4}, 5, false, "战利/风险",
        "这棵树没有叶子，根却很多，全部翻出地面，摊在路中间。\n"
        "有一根根须慢慢地、试探着，碰了碰你的鞋。",
        {
            O("割开手掌喂它", {FX(Fx::HP, -4), FX(Fx::TREASURE)},
              "它吸得很慢，很有礼貌。吸够了就松开，从根底下推出一样东西，像在道谢。\n"
              "掌心上没有伤口，只有一道浅浅的、已经长好的白线。"),
            C("砍断它", 13, {FX(Fx::TREASURE_ACTIVE)},
              "断面流出透明的、很稀的液体。其余几条根缩回去了，缩得很整齐。",
              {FX(Fx::HP, -4)},
              "刀被弹开了。几条根同时缠上小臂，用力，又松开。\n它们已经知道你有多硬。"),
        }));

    g_events.push_back(EV("E16", "母树的心跳", {4}, 7, true, "高危",
        "你听见它的心跳，是因为你在听自己心跳时，节奏对不上。\n"
        "多出来的那一下，从脚底传上来。\n"
        "脚下的泥土很软。软得像一层皮。",
        {
            C("伏下去贴近", 15, {FX(Fx::HEAL_FULL)},
              "心跳就在那里，很慢，很稳，把你的心跳带到了同一个节拍上。\n全身的伤口都在按那个节拍合拢。",
              {FX(Fx::HP_TO_ONE)},
              "心跳变了，变得很快——然后你意识到那是你自己的心跳。\n它把你的心跳和它的对齐了，对齐得太用力。"),
            O("退开", {}, "隔着一段距离听，那心跳就不再像是你的了。"),
            O("挖下去", {FX(Fx::SEVER, 2), FX(Fx::TREASURE)},
              "土下有什么东西缩了一下，像肌肉。\n你挖到一样坚硬、带着温度的东西，它在手里轻轻搏动。"),
        }));

    g_events.push_back(EV("E17", "最后的路标", {4}, 6, true, "情报",
        "路标是木头的，字褪了，只剩几何形状还能认。\n"
        "它指着两个方向。两支箭头一模一样——都指向你脚下。\n"
        "风没有吹动它。它也没有影子。",
        {
            O("读它", {FX(Fx::INFO_BOSS)},
              "木头里有声音，很近，在念一串顺序。\n你记住了：先防守，再呼吸，最后进攻。"),
            O("把它劈开", {FX(Fx::SEVER, 1), FX(Fx::HP, 4)},
              "木头裂开时里面是亮的。你从裂缝里取出一小块暖的东西。"),
        }));

    g_events.push_back(EV("E18", "将熄的火", {3, 4}, 6, false, "回复",
        "火堆快灭了，灰里还有一点红。\n"
        "火堆旁有一圈被坐平的草，很新鲜，像人刚走。\n"
        "你靠近，火就亮了一点。",
        {
            O("添柴（弃置 1 件珍宝）", {FX(Fx::DISCARD_TREASURE), FX(Fx::HP, 8)},
              "火忽然旺了，旺得过分，把周围的雾都逼退。\n很久没有这么暖过，暖到开始犯困。"),
            O("靠近取暖", {FX(Fx::HP, 3)}, "火不旺，但你伸手过去，它很配合地把热递给你。"),
            O("离开", {}, "你走开。火暗了一格，像松了一口气。"),
        }));

    g_events.push_back(EV("E19", "密林深处的回声", {4}, 4, true, "剧情",
        "林子的尽头有一段回声，但你还没有说话。\n"
        "它先开口了，说的是你平时会说的话——语气、停顿、全都一样。\n"
        "它在等你回答。",
        {
            O("回应", {FX(Fx::FIFTH)},
              "回声没有重复你的话。它回答了你。\n"
              "然后那条本来不该有的路出现了。路的尽头有光——不是出口的光，是更深处的光。"),
            O("沉默", {}, "回声又重复了一遍你的呼吸，然后安静了。"),
        }));

    g_events.push_back(EV("M01", "镜中的自己", {-1}, 10, true, "风险/战利",
        "墙上嵌着一面镜子，边缘长着苔。\n"
        "镜子里的人和你一样，只是比你晚半拍。\n"
        "它看着你，眼神里有很多话。",
        {
            C("先开口", 13, {FX(Fx::HP, 6)},
              "它听着，然后说了一句只有你自己说得出来的话。\n听到一半，你忽然不那么怕了：你发现它比你更怕。",
              {FX(Fx::HP, -4)},
              "它开始学你说话，说着说着，说出一句你从没说过的话。"),
            O("击碎镜子", {FX(Fx::TREASURE), FX(Fx::SEVER, 1)},
              "碎片落下来时，每一片里都有一个你，都在做同一个动作。\n你踩过去，踩碎最后一个。"),
        }));

    g_events.push_back(EV("M02", "倒流的雨", {-1}, 8, false, "回复",
        "雨从地面往云里去，砸在脸上是干的。\n"
        "水珠在空中悬着，慢慢上升。经过你的眼睛时停了一下，像在辨认你。",
        {
            O("走进雨里", {FX(Fx::HP, 4)},
              "水从伤口里被带走，带得很耐心。\n你没有感觉到失去，只感觉到空，然后再被填上。"),
            O("避到一边", {}, "雨从身边升上去，没有再碰你。"),
        }));

    g_events.push_back(EV("U01", "风", {0}, 3, false, "回复",
        "林子里起风了。\n"
        "风穿过树根，声音像有人在很远的地方吹一只没有孔的笛。",
        {
            O("靠着树歇一会儿", {FX(Fx::HP, 2)},
              "风把叶子吹下来，落在肩上一片，又落一片。\n你没有动。你觉得自己被允许在这儿多待一会儿。"),
            O("继续走", {}, "你站起身。风停在你起身的那一瞬间。"),
        }));

    g_events.push_back(EV("F01", "自然之息", {5}, 100, true, "剧情",
        "这里是空的。\n"
        "没有树，没有雾，没有路。\n"
        "只有呼吸——很多人的呼吸，或者很多个你的呼吸，从四面八方慢慢合上。\n"
        "你站在空的正中央，忽然明白这一路所有的声音为什么都在数数：它们在数你。",
        {
            O("呼吸", {}, "你跟着那个节奏呼吸。吸气时世界收拢，呼气时世界散开。"),
            O("回望", {}, "你回头看走过的路。那些路还在，只是顺序不对了。"),
            O("离去", {}, "你转身，往雾里走。身后有声音跟着走了一段，然后停下。"),
            O("屏息", {}, "你屏住呼吸，从那个空的地方走出去。"),
        }));
}

// ------------------------------------------------------------
// 全局运行状态
// ------------------------------------------------------------
static int g_layer = 1;
static bool g_mirage = false;
static bool g_revealNext = false;
static bool g_revealBoss = false;
static bool g_distort = false;      // 幻视「失真」
static bool g_showSummary = false;  // 结算页模式
static vector<int> g_visions;       // 当前生效的幻视（0 迷途 1 贪影 2 失真）
static size_t g_step = 0;           // 当前走到第几步（0 起）
static bool g_revealAll = false;    // 情报是否已揭示本层剩余节点
static Level* g_curLevel = nullptr; // 当前层，供情报事件重绘地图
static string g_forceEvent;         // 指定下一个要播放的事件 id（用于四层恶敌前的兜底）

struct RunStats {
    int trashWin = 0, pushback = 0, eliteWin = 0, bossWin = 0;
    int perfect = 0;
    int dmgDealt = 0, dmgTaken = 0;
    int events = 0, checks = 0, checkOk = 0;
    int mirage = 0;
    int treasures = 0, specials = 0;
    vector<string> route[5];        // 1..4 层走过的节点
};
static RunStats g_run;

// ------------------------------------------------------------
// 渲染
// ------------------------------------------------------------
// {看不懂} 中文在控制台占两个字符位，但 UTF-8 里是 3 个字节。
// 这里按「首字节判断编码长度，3 字节以上算 2 格」估算显示宽度，
// 侧栏和状态栏才能对齐。
static int cellWidth(const string& s) {
    int w = 0;
    for (size_t i = 0; i < s.size(); ) {
        unsigned char c = s[i];
        int len = 1;
        if ((c & 0x80) == 0) len = 1;
        else if ((c & 0xE0) == 0xC0) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if ((c & 0xF8) == 0xF0) len = 4;
        w += (len >= 3) ? 2 : 1;
        i += (size_t)len;
    }
    return w;
}

static vector<string> wrapToCells(const string& s, int maxCells) {
    vector<string> out;
    string cur;
    int w = 0;
    for (size_t i = 0; i < s.size(); ) {
        unsigned char c = s[i];
        int len = 1;
        if ((c & 0x80) == 0) len = 1;
        else if ((c & 0xE0) == 0xC0) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if ((c & 0xF8) == 0xF0) len = 4;
        string ch = s.substr(i, (size_t)len);
        int cw = (len >= 3) ? 2 : 1;
        if (w + cw > maxCells && !cur.empty()) {
            out.push_back(cur);
            cur.clear();
            w = 0;
        }
        cur += ch;
        w += cw;
        i += (size_t)len;
    }
    if (!cur.empty() || out.empty()) out.push_back(cur);
    return out;
}

static string padTo(const string& s, int cells) {
    string r = s;
    int w = cellWidth(s);
    for (int i = w; i < cells; ++i) r += ' ';
    return r;
}

static void rawAt(int x, int y, const string& s) {
    if (!g_hOut) return;
    COORD c;
    c.X = (SHORT)x;
    c.Y = (SHORT)y;
    SetConsoleCursorPosition(g_hOut, c);
    fwrite(s.data(), 1, s.size(), stdout);
    fflush(stdout);
}

static string statusLine() {
    if (!g_player) return "";
    const Player& p = *g_player;
    ostringstream o;
    o << " 伤 " << p.hp << "/" << p.hpMax
      << " | 攻 " << p.atk
      << " | 势 " << p.momentum
      << " | 年轮 " << p.rings
      << " | 慈 " << p.mercy << " 断 " << p.sever
      << " | 第" << g_layer << "层 步" << (g_step + 1)
      << " | 珍宝 " << p.treasures.size() << "/" << p.slots
      << " | 行囊 " << p.bag.size() << "/2";
    if (g_mirage) {
        o << " | 幻境";
        if (!g_visions.empty()) {
            o << "（";
            for (size_t i = 0; i < g_visions.size(); ++i) {
                if (i) o << "/";
                o << (g_visions[i] == 0 ? "迷途" : g_visions[i] == 1 ? "贪影" : "失真");
            }
            o << "）";
        }
    }
    if (p.hasLetter) o << " | 密信";
    if (p.hasAsh) o << " | 灰烬";
    return o.str();
}

static vector<string> sidebarLines(int SW) {
    vector<string> out;
    if (!g_player) return out;
    const Player& p = *g_player;
    out.push_back("珍宝 " + to_string(p.treasures.size()) + "/" + to_string(p.slots));
    if (p.treasures.empty()) out.push_back("（空）");
    for (size_t i = 0; i < p.treasures.size(); ++i) {
        int id = p.treasures[i];
        out.push_back("· " + g_treasures[id].name + (g_treasures[id].active ? "［主动］" : "［被动］"));
        vector<string> w = wrapToCells(g_treasures[id].desc, SW - 3);
        for (const string& x : w) out.push_back("  " + x);
    }
    out.push_back("");
    out.push_back("行囊 " + to_string(p.bag.size()) + "/2");
    if (p.bag.empty()) out.push_back("（空）");
    for (size_t i = 0; i < p.bag.size(); ++i) {
        int id = p.bag[i];
        out.push_back("· " + g_specials[id].name);
        vector<string> w = wrapToCells(g_specials[id].desc, SW - 3);
        for (const string& x : w) out.push_back("  " + x);
    }
    out.push_back("");
    if (p.hasLetter) out.push_back("密信：战前可见意图");
    if (p.hasAsh) out.push_back("灰烬：骰面可改 6");
    return out;
}

// {我想要的} 界面要求：底部常驻状态栏 + 右侧珍宝效果详情（防止忘记自己有什么）。
// {AI生成} 具体实现是帧缓冲 + Win32 光标定位，每次需要输入时整屏重绘。
static void renderFrame() {
    static bool fast = getenv("ZRZ_FAST") != nullptr;
    if (fast) return;
    if (!g_hOut) return;

    // {我想要的} 结算页要整屏通栏，不和战斗界面混在一起
    if (g_showSummary) {                 // 结算页：整屏通栏
        int rows = g_H - 2;
        vector<string> lines;
        for (const string& l : g_log) {
            vector<string> w = wrapToCells(l, g_W - 3);
            for (const string& x : w) lines.push_back(x);
        }
        if ((int)lines.size() > rows) lines.erase(lines.begin(), lines.end() - rows);
        FILE* dump2 = nullptr;
        if (getenv("ZRZ_DUMP")) dump2 = fopen("frame.log", "ab");
        if (dump2) fprintf(dump2, "===== frame =====\n");

        string blank(g_W, ' ');
        for (int i = 0; i < g_H; ++i) rawAt(0, i, blank);
        for (int i = 0; i < rows; ++i) {
            string t = (i < (int)lines.size()) ? lines[i] : "";
            rawAt(0, i, padTo(t, g_W));
            if (dump2) fprintf(dump2, "%s\n", padTo(t, g_W).c_str());
        }
        if (dump2) { fprintf(dump2, "%s\n", string(g_W, '-').c_str()); fclose(dump2); }
        string sep(g_W, '-');
        rawAt(0, g_H - 2, sep);
        rawAt(0, g_H - 1, blank);
        SetConsoleCursorPosition(g_hOut, COORD{0, (SHORT)(g_H - 1)});
        return;
    }
    int SW = (g_W >= 100) ? 34 : 26;
    int LW = g_W - SW - 1;
    int rows = g_H - 3;
    if (rows < 5) rows = 5;

    vector<string> lines;
    for (const string& l : g_log) {
        vector<string> w = wrapToCells(l, LW - 1);
        for (const string& x : w) lines.push_back(x);
    }
    if ((int)lines.size() > rows) lines.erase(lines.begin(), lines.end() - rows);

    vector<string> side = sidebarLines(SW);

    string blank(g_W, ' ');
    for (int i = 0; i < g_H; ++i) rawAt(0, i, blank);

    FILE* dump = nullptr;
    if (getenv("ZRZ_DUMP")) dump = fopen("frame.log", "ab");
    if (dump) fprintf(dump, "===== frame =====\n");

    for (int i = 0; i < rows; ++i) {
        string left = (i < (int)lines.size()) ? lines[i] : "";
        rawAt(0, i, padTo(left, LW));
        rawAt(LW, i, "|");
        string sd = (i < (int)side.size()) ? side[i] : "";
        if (cellWidth(sd) > SW - 1) {
            string cut;
            int cw2 = 0;
            for (size_t k = 0; k < sd.size(); ) {
                unsigned char c2 = sd[k];
                int l2 = ((c2 & 0x80) == 0) ? 1 : ((c2 & 0xE0) == 0xC0) ? 2 : ((c2 & 0xF0) == 0xE0) ? 3 : 4;
                int w2 = (l2 >= 3) ? 2 : 1;
                if (cw2 + w2 > SW - 1) break;
                cut += sd.substr(k, (size_t)l2);
                cw2 += w2;
                k += (size_t)l2;
            }
            sd = cut;
        }
        rawAt(LW + 1, i, padTo(sd, SW - 1));
        if (dump) fprintf(dump, "%s|%s\n", padTo(left, LW).c_str(), padTo(sd, SW - 1).c_str());
    }
    if (dump) {
        fprintf(dump, "%s\n%s\n", string(g_W, '-').c_str(), padTo(statusLine(), g_W).c_str());
        fclose(dump);
    }

    string sep(g_W, '-');
    rawAt(0, g_H - 3, sep);
    rawAt(0, g_H - 2, padTo(statusLine(), g_W));
    rawAt(0, g_H - 1, blank);
    SetConsoleCursorPosition(g_hOut, COORD{0, (SHORT)(g_H - 1)});
}

static void uiPrompt(const string& text) {
    rawAt(0, g_H - 1, padTo(text, g_W));
}

static void uiInit() {
    SetConsoleOutputCP(CP_UTF8);
    g_hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    COORD bs;
    bs.X = 120; bs.Y = 40;
    SetConsoleScreenBufferSize(g_hOut, bs);
    SMALL_RECT rc;
    rc.Left = 0; rc.Top = 0; rc.Right = 109; rc.Bottom = 33;
    SetConsoleWindowInfo(g_hOut, TRUE, &rc);
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (GetConsoleScreenBufferInfo(g_hOut, &info)) {
        g_W = info.srWindow.Right - info.srWindow.Left + 1;
        g_H = info.srWindow.Bottom - info.srWindow.Top + 1;
    }
    if (g_W < 80) g_W = 80;
    if (g_H < 20) g_H = 20;
    cout.rdbuf(&g_logbuf);
}

// ------------------------------------------------------------
// 玩家技能与珍宝
// ------------------------------------------------------------
static bool hasTreasure(const Player& p, int id) {
    for (int t : p.treasures) if (t == id) return true;
    return false;
}
static void syncAtk(Player& p) {
    p.atk = 2 + p.rings / 3;
    if (p.atk > 8) p.atk = 8;
}

static void gainTreasure(Player& p, int id) {
    p.treasures.push_back(id);
    ++g_run.treasures;
    cout << "  你收好了「" << g_treasures[id].name << "」。\n";
    if (id == 5) { p.diceCount += 1; }      // 双生骰
    if (id == 17) { p.diceFaces += 1; }     // 轻羽
    if (id == 19) { p.hpMax += 4; p.hp += 4; }  // 石苔披风
}

static int pickTreasureId(Player& p, bool preferActive) {
    vector<pair<int, int>> pool;   // id, weight
    for (size_t i = 0; i < g_treasures.size(); ++i) {
        const TreasureDef& t = g_treasures[i];
        if (t.fromLayer > g_layer) continue;
        int owned = 0;
        for (int x : p.treasures) if (x == (int)i) ++owned;
        if (owned > 0 && i != 0) continue;      // 护枝可叠 2 层
        if (owned >= 2) continue;
        int w = t.active ? 5 : 3;   // 被动变多之后调低单件权重，保证主动珍宝仍常出现
        if (preferActive && t.active) w += 10;
        if (!preferActive && !t.active) w += 10;
        pool.push_back({(int)i, w});
    }
    if (pool.empty()) return -1;
    int total = 0;
    for (auto& x : pool) total += x.second;
    int roll = rnd(total);
    for (auto& x : pool) { roll -= x.second; if (roll < 0) return x.first; }
    return pool.back().first;
}

// {我修改} 原版抽到重复珍宝时会浪费一次抽取机会，导致三选一只剩两个。
// 现在改为：重复就继续抽，直到凑满 3 个不同候选（或池子确实不够）。
static void removeTreasureAt(Player& p, size_t idx) {
    int id = p.treasures[idx];
    if (id == 5) p.diceCount -= 1;        // 双生骰：换下时退回多的那颗骰子
    if (id == 17) p.diceFaces -= 1;       // 轻羽
    if (id == 19) {                        // 石苔披风
        p.hpMax = max(8, p.hpMax - 4);
        p.hp = min(p.hp, p.hpMax);
    }
    p.treasures.erase(p.treasures.begin() + idx);
}

static void offerTreasure(Player& p, bool preferActive) {
    vector<int> cand;
    for (int attempt = 0; attempt < 200 && (int)cand.size() < 3; ++attempt) {
        int id = pickTreasureId(p, preferActive);
        if (id < 0) break;
        bool dup = false;
        for (int c : cand) if (c == id) dup = true;
        if (!dup) cand.push_back(id);
    }
    if (cand.empty()) { cout << "  什么也没有。\n"; return; }

    // 第一步：先选「要拿哪一件新的」（槽满时也一样，先让玩家看清新东西）
    int chosen = 0;
    if (cand.size() > 1) {
        show("它留下了 " + to_string(cand.size()) + " 样东西。你只能带走一样。");
        vector<string> opts;
        for (int id : cand) opts.push_back(g_treasures[id].name + " —— " + g_treasures[id].desc);
        chosen = ask(opts);
    }
    int newId = cand[chosen];

    // 还有空位，直接收下
    if ((int)p.treasures.size() < p.slots) {
        gainTreasure(p, newId);
        return;
    }

    // 第二步：槽满了，再让玩家从自己现有的珍宝里挑一件换下来
    show("你带不下了。要换下哪一件？");
    vector<string> olds;
    for (size_t i = 0; i < p.treasures.size(); ++i) {
        int id = p.treasures[i];
        olds.push_back(g_treasures[id].name + " —— " + g_treasures[id].desc);
    }
    olds.push_back("都不换（放下「" + g_treasures[newId].name + "」，换回 6 点伤）");
    int o = ask(olds);
    if (o == (int)p.treasures.size()) {
        p.hp = min(p.hpMax, p.hp + 6);
        cout << "  你把它放下了。身上轻了一点，也暖了一点。\n";
        return;
    }
    int oldId = p.treasures[o];
    removeTreasureAt(p, (size_t)o);
    cout << "  你换下了「" << g_treasures[oldId].name << "」，留下「" << g_treasures[newId].name << "」。\n";
    gainTreasure(p, newId);
}

static void gainSpecial(Player& p) {
    vector<int> pool;
    for (size_t i = 0; i < g_specials.size(); ++i) {
        bool owned = false;
        for (int b : p.bag) if (b == (int)i) owned = true;
        if (!owned) pool.push_back((int)i);
    }
    if (pool.empty()) return;
    vector<int> cand;
    for (int k = 0; k < 3 && !pool.empty(); ++k) {
        int idx = rnd((int)pool.size());
        cand.push_back(pool[idx]);
        pool.erase(pool.begin() + idx);
    }
    show("它身上掉下来 " + to_string(cand.size()) + " 样东西。这些东西不在这一层。");
    vector<string> opts;
    for (int id : cand) opts.push_back(g_specials[id].name + " —— " + g_specials[id].desc);
    int c = ask(opts);
    int id = cand[c];
    if (p.bag.size() >= 2) {
        cout << "  行囊满了。你换下了 " << g_specials[p.bag[0]].name << "。\n";
        p.bag[0] = id;
    } else {
        p.bag.push_back(id);
    }
    cout << "  你收好了「" << g_specials[id].name << "」。\n";
    ++g_run.specials;
    if (id == 4) { p.hpMax -= 5; p.hp = min(p.hp, p.hpMax); p.slots += 1; }
    if (id == 5) p.hasSeed = true;
    if (id == 6) { p.pouchDice = true; p.diceFaces = 4; p.diceCount += 1; }
    if (id == 0) p.forcedEnvelope = true;
    if (id == 1) p.stashDice = true;
    if (id == 2) p.keepBlock = true;
    if (id == 3) p.echoRoot = true;
}

static void showMap(const Level& L, bool reveal);   // 前向声明

static void applyFx(Player& p, const Fx& f) {
    switch (f.kind) {
        case Fx::HP:
            if (f.a < 0) p.hp += f.a;
            else p.hp = min(p.hpMax, p.hp + f.a);
            break;
        case Fx::MAXHP:
            p.hpMax = max(8, p.hpMax + f.a);
            p.hp = min(p.hp, p.hpMax);
            break;
        case Fx::TREASURE: offerTreasure(p, false); break;
        case Fx::TREASURE_ACTIVE: offerTreasure(p, true); break;
        case Fx::INFO:
            g_revealNext = true;
            if (g_curLevel) {
                g_revealAll = true;
                cout << "  你知道了这一层还有什么在前面。\n";
                showMap(*g_curLevel, true);
            }
            break;
        case Fx::INFO_BOSS: g_revealBoss = true; break;
        case Fx::MERCY: p.mercy += f.a; break;
        case Fx::SEVER: p.sever += f.a; break;
        case Fx::LETTER: p.hasLetter = true; cout << "  你得到了「古老密信」。\n"; break;
        case Fx::ASH: p.hasAsh = true; cout << "  你得到了「古老灰烬」。\n"; break;
        case Fx::CHECKMOD:
            if (p.checkMod < 5) { p.checkMod += f.a; cout << "  检定修正 +1（当前 +" << p.checkMod << "）。\n"; }
            break;
        case Fx::SLOT: p.slots += f.a; cout << "  珍宝槽 +1（当前 " << p.slots << " 格）。\n"; break;
        case Fx::FIFTH: p.fifthOpen = true; cout << "  林子深处那条路出现了。\n"; break;
        case Fx::DISCARD_TREASURE:
            if (!p.treasures.empty()) {
                int idx = rnd((int)p.treasures.size());
                cout << "  你留下了「" << g_treasures[p.treasures[idx]].name << "」。\n";
                p.treasures.erase(p.treasures.begin() + idx);
            } else {
                cout << "  你身上没有可以留下的东西。\n";
            }
            break;
        case Fx::HEAL_FULL: p.hp = p.hpMax; cout << "  你的伤全部合拢了。\n"; break;
        case Fx::HP_TO_ONE: p.hp = 1; cout << "  你趴在地上，只来得及把自己的气抢回来。\n"; break;
        case Fx::UNOPENED: p.unopenedLetter = true; break;
        default: break;
    }
}

// ------------------------------------------------------------
// 事件抽选
// ------------------------------------------------------------
// {AI生成} 事件权重 = 基础权重 × 状态乘数（低血提高回复、降低风险等）
// {我想要的} 乘数表来自《冥想中的事件安排》第二节
static double eventWeight(const EvDef& e, const Player& p, const vector<string>& seen) {
    double w = e.weight;
    double hpRatio = (double)p.hp / p.hpMax;
    bool isRecover = e.tags.find("回复") != string::npos;
    bool isRisk = e.tags.find("风险") != string::npos;
    bool isHigh = e.tags.find("高危") != string::npos;
    bool isLoot = e.tags.find("战利") != string::npos;
    if (g_distort && (isRisk || isHigh)) w *= 2.0;

    if (hpRatio <= 0.30) {
        if (isRecover) w *= 3.0;
        if (isRisk) w *= 0.4;
        if (isHigh) return 0.0;
    } else if (hpRatio <= 0.50) {
        if (isRecover) w *= 1.6;
    } else if (hpRatio >= 0.80) {
        if (isRecover) w *= 0.5;
    }
    if ((int)p.treasures.size() >= p.slots && isLoot) w *= 0.4;
    if ((int)p.treasures.size() <= 1 && isLoot) w *= 1.6;
    if (p.hpMax <= 16 && e.tags.find("代价") != string::npos) w *= 0.5;
    if (e.tags.find("可用道具") != string::npos && p.hasAsh) w *= 2.0;
    if (e.id == "E19" && p.hasLetter) w *= 2.5;
    if (p.mercy >= 2 && e.tags.find("记痕") != string::npos) w *= 1.5;
    if (p.sever >= 2 && e.tags.find("记痕") != string::npos) w *= 1.5;

    if (!e.once) {
        int n = 0;
        for (const string& s : seen) if (s == e.id) ++n;
        w *= pow(0.6, n);
    }
    if (w < 0.2) w = 0.2;
    if (w > 4.0) w = 4.0;
    return w;
}

static bool layerMatches(const EvDef& e, int layer, bool mirage) {
    for (int l : e.layers) {
        if (l == 0) return true;
        if (mirage && l == -1) return true;
        if (!mirage && l == layer) return true;
    }
    return false;
}

static bool eventAllowed(const EvDef& e, const Player& p) {
    if (e.id == "E19") return p.hasLetter || p.unopenedLetter;
    if (e.id == "E10") return true;
    return true;
}

static const EvDef* drawEvent(const Player& p, const vector<string>& seen, bool mirage) {
    vector<const EvDef*> pool;
    vector<double> ws;
    for (const EvDef& e : g_events) {
        if (e.id == "F01") continue;
        if (!layerMatches(e, g_layer, mirage)) continue;
        // {我修改} 原来用 atoi 把 id 转成数字，"M01" 和 "E01" 都变成 1，
        // 于是拿过信封之后，幻境的「镜中的自己」被永久过滤。改为存完整字符串 id。
        if (e.once) {
            bool done = false;
            for (const string& s : seen) if (s == e.id) done = true;
            if (done) continue;
        }
        if (!eventAllowed(e, p)) continue;
        double w = eventWeight(e, p, seen);
        if (w <= 0.0) continue;
        pool.push_back(&e);
        ws.push_back(w);
    }
    if (pool.empty()) {
        for (const EvDef& e : g_events) if (e.id == "U01") return &e;
        return nullptr;
    }
    double total = 0;
    for (double w : ws) total += w;
    double r = (double)rnd(10000) / 10000.0 * total;
    for (size_t i = 0; i < pool.size(); ++i) {
        r -= ws[i];
        if (r <= 0) return pool[i];
    }
    return pool.back();
}

static void envelopeSecondStep(Player& p) {
    vector<string> opts = {"把空信封收好", "把空信封也烧掉"};
    int c = ask(opts);
    if (c == 0) {
        show("你把空信封折起来，塞进口袋。它比看上去要轻，轻得像已经用完了。");
        return;
    }
    if (p.hp <= 6) {
        show("你现在承受不起这个。");
        return;
    }
    show("火苗从封口的针脚里钻出来，比你预想的快。\n"
         "火舌舔到了信纸的一角。你拍灭它的时候，那一角已经黑了，上面的字没有了。\n"
         "虎口烫起一个泡。这点疼会留很久。");
    p.hp -= 6;
    p.hpMax = max(8, p.hpMax - 2);
    p.hp = min(p.hp, p.hpMax);
    p.hasAsh = true;
    p.sever += 1;
    show("你得到了「古老灰烬」。被火燎过的密信失去了完整意图预览的效果。");
}

// {AI生成} 事件执行流程：抽选 → 展示 → 选项 → 检定 → 结算 → 记入已出现
static void runEvent(Player& pOut, vector<string>& seen, bool mirage) {
    const EvDef* ev = nullptr;

    if (!g_forceEvent.empty()) {
        for (const EvDef& e : g_events) if (e.id == g_forceEvent) ev = &e;
        g_forceEvent.clear();
    }

    // 只有满足开启条件时，这个事件才会出现；出现概率提到 85%（每个四层冥想节点各判定一次）
    if (!ev && g_layer == 4 && !mirage) {
        bool eligible = pOut.hasLetter || pOut.unopenedLetter;
        bool done = false;
        for (const string& s2 : seen) if (s2 == "E19") done = true;
        // 满足条件就必定出现：它是唯一的开门钥匙，错过一次整局白拿
        if (eligible && !done) {
            for (const EvDef& e : g_events) if (e.id == "E19") ev = &e;
        }
    }    // 未寄出的信：强制信封
    if (pOut.forcedEnvelope) {
        for (const EvDef& e : g_events) if (e.id == "E01") ev = &e;
        pOut.forcedEnvelope = false;
    }
    // 一层首个冥想节点：80% 信封保底
    static bool firstMedDone = false;
    // {我想要的} 一层第一个冥想节点 80% 必出信封——这是原始设定，
    // 我用保底判定而不是提高权重来复原它
    if (!ev && g_layer == 1 && !firstMedDone) {
        firstMedDone = true;
        if (chance(80)) {
            for (const EvDef& e : g_events) if (e.id == "E01") ev = &e;
        }
    }

    if (!ev) ev = drawEvent(pOut, seen, mirage);

    if (!ev) { pauseKey(); return; }
    seen.push_back(ev->id);
    ++g_run.events;

    show(ev->show_);
    gap();

    vector<string> labels;
    for (const EvOpt& o : ev->opts) {
        string l = o.label;
        if (o.needItem == 1 && !pOut.hasLetter) l += "（需要古老密信）";
        if (o.needItem == 2 && !pOut.hasAsh) l += "（需要古老灰烬）";
        labels.push_back(l);
    }
    int c = ask(labels);
    const EvOpt& o = ev->opts[c];

    if (o.needItem == 1 && !pOut.hasLetter) {
        show("你没有那件东西。");
        pauseKey();
        return;
    }
    if (o.needItem == 2 && !pOut.hasAsh) {
        show("你没有那件东西。");
        pauseKey();
        return;
    }

    if (o.check) {
        int roll = rnd(20) + 1;
        int total = roll + pOut.checkMod + o.tactic + (hasTreasure(pOut, 16) ? 1 : 0);   // 回音铃
        int dc = o.dc + pOut.sceneDcMod;
        bool ok = (roll == 20) || (roll != 1 && total >= dc);
        ++g_run.checks;
        if (ok) ++g_run.checkOk;
        cout << "  掷 " << roll << " —— " << (ok ? "成功" : "失败");
        if (pOut.sceneDcMod > 0) cout << "（幻视·迷途：DC +" << pOut.sceneDcMod << "）";
        cout << "。\n";
        if (ok) {
            if (!o.okText.empty()) show(o.okText);
            for (const Fx& f : o.ok) applyFx(pOut, f);
        } else {
            if (!o.failText.empty()) show(o.failText);
            for (const Fx& f : o.fail) applyFx(pOut, f);
        }
    } else {
        if (!o.okText.empty()) show(o.okText);
        for (const Fx& f : o.ok) applyFx(pOut, f);
        // 信封第二段
        if (ev->id == "E01" && c == 0) envelopeSecondStep(pOut);
    }
    pauseKey();
}

// ------------------------------------------------------------
// 战斗：杂兵（检定式）
// ------------------------------------------------------------
// {AI生成} 主动珍宝的通用使用逻辑（杂兵战与骰池战共用）
static bool useActiveTreasureBattle(Player& p, vector<bool>& used,
                                    int& dmgBonus, bool& autoWin, bool& reroll,
                                    bool& reflect, bool trashMode,
                                    int& enemyHp, int& usedId,
                                    int& checkBonus, bool& ashToSix) {
    // {我修改} 原版只判断「是不是主动」「这场用过没」，漏了「玩家是否拥有」，
    // 导致没捡到的珍宝也能在战斗里使用。这行拥有判定是我反馈后补的。
    int ashIdx = (int)g_treasures.size();            // 哨兵下标：古老灰烬
    vector<int> avail;
    for (size_t i = 0; i < g_treasures.size(); ++i) {
        if (!hasTreasure(p, (int)i)) continue;       // 必须真的拥有
        if (!g_treasures[i].active || used[i]) continue;
        avail.push_back((int)i);
    }
    if (p.hasAsh && !used[ashIdx]) avail.push_back(ashIdx);   // 事件专属主动道具
    if (avail.empty()) { show("没有可以用的东西。"); return false; }
    vector<string> opts;
    for (int id : avail) {
        if (id == ashIdx) opts.push_back("古老灰烬 —— 每场一次：1 颗骰面改为 6；检定式中 +3 修正");
        else opts.push_back(g_treasures[id].name + " —— " + g_treasures[id].desc);
    }
    opts.push_back("算了");
    int c = ask(opts);
    if (c == (int)avail.size()) return false;
    int id = avail[c];
    used[id] = true;
    usedId = id;
    if (id == ashIdx) {                              // 古老灰烬
        if (trashMode) {
            checkBonus += 3;
            show("灰烬在你指间亮了一下。这一回合的检定 +3。");
        } else {
            ashToSix = true;
            show("灰烬在你指间亮了一下。");
        }
        return true;
    }
    switch (id) {
        case 6: p.hp = min(p.hpMax, p.hp + 6); show("你恢复了 6 点伤。"); break;
        case 7: dmgBonus += trashMode ? 2 : 3; show("刺藤收紧。这一下会更重。"); break;
        case 8:
            if (trashMode) { enemyHp -= 6; show("灼心木烧穿了它。"); }
            else { dmgBonus += 6; show("灼心木烧穿了它。"); }
            break;
        case 9: reflect = true; show("荆棘在你身上张开。"); break;
        case 10: reroll = true; show("你把这一下重新掷了一次。"); break;
        case 11: autoWin = true; show("影子被绑住了。这一下它躲不开。"); break;
        default: break;
    }
    return true;
}

// {我想要的} 杂兵战不再限制 3 回合（容易放跑、拿不到收益），
// 稳守改为「蓄力反击」而不是磨血，都是我的要求。
// {AI生成} 检定判定、伤害公式等按《战斗与掉落设计》实现。
static bool trashBattle(const EnemyDef& base, Player& p, bool mirage) {
    EnemyDef e = base;
    int hp = e.hp, atk = e.atk, dc = e.dc;
    if (mirage) { hp += 2; atk += 1; dc += 1; }

    vector<bool> used(g_treasures.size() + 2, false);   // 多留一格给古老灰烬
    bool firstAtk = true;
    bool firstRound = true;
    int fails = 0;
    if (hasTreasure(p, 15)) {                 // 静息草
        p.hp = min(p.hpMax, p.hp + 2);
    }
    int charge = 0;      // 稳守蓄力：每层下一击 +3，最多 2 层

    show(e.intro);
    gap();
    cout << "  " << e.name << " ｜ " << hp << " ｜ 攻击 " << atk << " ｜ DC " << dc << "\n";

    for (int round = 1; round <= 40; ++round) {
        gap();
        cout << "  第 " << round << " 回合 ｜ 你 " << p.hp << "/" << p.hpMax
             << " ｜ " << e.name << " " << max(0, hp) << "\n";

        int dmgBonus = 0;
        bool autoWin = false, reroll = false, reflect = false;

        // 主动珍宝（自由动作，每场每件一次）
        int checkBonus = 0; bool ashToSix = false;
        bool hasActive = false;
        for (size_t i = 0; i < g_treasures.size(); ++i)
            if (g_treasures[i].active && !used[i] && hasTreasure(p, (int)i)) hasActive = true;
        if (p.hasAsh && !used[g_treasures.size()]) hasActive = true;   // 古老灰烬
        if (hasActive) {
            vector<string> pre = {"使用珍宝", "直接选战术"};
            cout << "  （你身上还有能用的东西）\n";
            if (ask(pre) == 0) {
                int usedId = -1;
                useActiveTreasureBattle(p, used, dmgBonus, autoWin, reroll, reflect, true, hp, usedId, checkBonus, ashToSix);
                if (hp <= 0) break;
            }
        }

        vector<string> tac = {"强攻（+3）", "突袭（−2，伤害翻倍）", "稳守（+4，蓄力反击）"};
        int t = ask(tac);

        int roll = rnd(20) + 1;
        if (reroll) {
            cout << "  掷 " << roll << " —— 重掷。\n";
            roll = rnd(20) + 1;
        }
        int tacticMod = (t == 0 ? 3 : (t == 1 ? -2 : 4));
        int total = roll + p.checkMod + tacticMod + p.sceneDcMod + checkBonus;
        if (hasTreasure(p, 5)) total += 2;
        bool ok = autoWin || roll == 20 || (roll != 1 && total >= dc);
        cout << "  掷 " << roll << "（" << total << " vs " << dc;
        if (p.sceneDcMod > 0) cout << "，含幻视 +" << p.sceneDcMod;
        cout << "）" << (ok ? " —— 成功" : " —— 失败") << "\n";

        if (ok) {
            if (t == 2) {
                charge = min(2, charge + 1);
                cout << "  你稳住了呼吸。（下一击 +" << charge * 3 << "）\n";
            }
            int dmg = (t == 0) ? (p.atk + 2 - e.arm)
                     : (t == 1) ? (2 * p.atk + 2 - e.arm)
                     : 0;
            if (firstAtk && hasTreasure(p, 1)) dmg += 2;
            dmg += dmgBonus;
            if (t != 2 && charge > 0) {
                dmg += charge * 3;
                charge = 0;
            }
            if (t != 2 && dmg < 1) dmg = 1;
            if (roll == 20) dmg *= 2;
            hp -= dmg;
            g_run.dmgDealt += dmg;
            firstAtk = false;
            if (dmg > 0) cout << "  它受到 " << dmg << " 点伤。\n";
        } else {
            int taken = atk;
            if (hasTreasure(p, 2)) taken -= 1;         // 腐叶护符
            if (hasTreasure(p, 3)) taken -= 1;         // 苔甲
            if (t == 2) taken -= 3;                    // 稳守
            if (t == 2 && hasTreasure(p, 12)) taken -= 2;   // 苔甲片
            if (firstRound && hasTreasure(p, 0)) taken -= 2;  // 护枝
            if (roll == 1 && !hasTreasure(p, 14)) taken += 2;   // 硬刺藤
            // {我修改} 连续失败保护：同一场第 2 次及以后失败，受伤 −2
            if (fails >= 1 && taken > 2) {                    // 连续失败保护
                taken -= 2;
                cout << "  你已经知道它会怎么打你了。（受伤 −2）\n";
            }
            // {我修改} 低血保护：残血时受伤再 −1，避免一段霉运直接带走
            if (p.hp <= p.hpMax / 4 && taken > 0) {           // 低血保护
                taken -= 1;
                cout << "  你伤得太重，它反而收了力。（受伤 −1）\n";
            }
            ++fails;
            if (taken < 0) taken = 0;
            p.hp -= taken;
            g_run.dmgTaken += taken;
            cout << "  你受到 " << taken << " 点伤。\n";
            if (reflect) { hp -= 4; cout << "  荆棘反伤 4 点。\n"; }
        }
        firstRound = false;

        if (hp <= 0) {
            cout << "\n  ";
            show(e.death);
            return true;
        }
        if (p.hp <= 0) return false;

        if (round >= 8) {
            int k = round - 7;
            p.hp -= k;
            cout << "  林子开始收拢。你受到 " << k << " 点伤。\n";
            if (p.hp <= 0) return false;
        }
    }
    return false;   // 安全阀：极小概率出现的僵持
}

// ------------------------------------------------------------
// 战斗：精英 / 恶敌（骰池式）
// ------------------------------------------------------------
static string intentDesc(const Intent& it) {
    string s = it.label;
    if (it.dmg > 0) s += " " + to_string(it.dmg);
    if (it.armor > 0) s += " " + to_string(it.armor);
    if (it.bind) s += "（缚）";
    if (it.corrode) s += "（侵蚀）";
    return s;
}

static int pickIntent(const vector<Intent>& list) {
    int total = 0;
    for (const Intent& i : list) total += i.weight;
    int r = rnd(total);
    for (size_t k = 0; k < list.size(); ++k) {
        r -= list[k].weight;
        if (r < 0) return (int)k;
    }
    return 0;
}

// {AI生成} 骰池战主循环：公开意图 → 掷骰 → 分配 → 敌人结算 → 状态结算
// {看不懂} 循环上限写的是 40 回合，AI 说是「安全阀」，防止某个分支漏了退出条件变成死循环。
static bool diceBattle(const EnemyDef& base, Player& p, bool mirage) {
    EnemyDef e = base;
    int hp = e.hp;
    int arm = e.arm;
    if (mirage) { hp += 2; }
    vector<Intent> p1 = e.p1, p2 = e.p2;
    if (mirage) {
        for (Intent& i : p1) i.dmg += 1;
        for (Intent& i : p2) i.dmg += 1;
    }

    // 战前预生成两阶段的意图序列：本场实际按这个顺序出手
    vector<int> seq1, seq2;
    for (int t = 0; t < 40; ++t) seq1.push_back(pickIntent(p1));
    for (int t = 0; t < 40 && !p2.empty(); ++t) seq2.push_back(pickIntent(p2));
    size_t idx1 = 0, idx2 = 0;

    int block = 0, momentum = 0, corrode = 0, bindNext = 0, armorTurn = 0;
    bool phase2 = false;
    vector<bool> used(g_treasures.size() + 2, false);   // 多留一格给古老灰烬
    vector<int> lastDice;

    p.momentum = 0;
    if (hasTreasure(p, 15)) p.hp = min(p.hpMax, p.hp + 2);   // 静息草
    if (hasTreasure(p, 0)) block += 2;
    // 空骰囊里的骰子
    vector<int> extraDice = p.stashedDice;
    p.stashedDice.clear();

    show(e.intro);
    gap();

    // 战前显示 = 本场实际会执行的顺序（不再显示「意图池」）
    bool reveal = p.hasLetter || (g_revealBoss && e.boss);
    if (reveal) {
        cout << "  ── 意图序列（本场实际出手顺序）──\n";
        size_t n1 = min(seq1.size(), (size_t)6);
        for (size_t i = 0; i < n1; ++i) cout << "   " << (i + 1) << ". " << intentDesc(p1[seq1[i]]) << "\n";
        if (n1 < seq1.size()) cout << "   …（后面还有 " << (seq1.size() - n1) << " 回合）\n";
        if (!p2.empty()) {
            cout << "  ── 第二阶段 ──\n";
            size_t n2 = min(seq2.size(), (size_t)6);
            for (size_t i = 0; i < n2; ++i) cout << "   " << (i + 1) << ". " << intentDesc(p2[seq2[i]]) << "\n";
        }
        if (g_revealBoss && e.boss) g_revealBoss = false;
        pauseKey();
    }

    for (int turn = 1; turn <= 40; ++turn) {
        if (hp <= 0) break;
        const vector<Intent>& list = (phase2 ? p2 : p1);
        int ii = phase2 ? seq2[idx2++ % seq2.size()] : seq1[idx1++ % seq1.size()];
        const Intent& it = list[ii];
        int nextIi = phase2 ? seq2[idx2 % seq2.size()] : seq1[idx1 % seq1.size()];
        armorTurn = it.armor;

        gap();
        cout << "  " << e.name << "  " << hp << "/" << (mirage ? base.hp + 2 : base.hp)
             << " ｜ 意图：" << intentDesc(it)
             << " ｜ 下一回合：" << intentDesc(list[nextIi]) << "\n";
        cout << "  你 " << p.hp << "/" << p.hpMax << " ｜ 势 " << momentum
             << " ｜ 格挡 " << block << "\n";

        // 掷骰
        vector<int> dice = extraDice;
        extraDice.clear();
        for (int i = 0; i < p.diceCount; ++i) dice.push_back(rnd(p.diceFaces) + 1);
        if (bindNext > 0 && !dice.empty()) {
            int idx = rnd((int)dice.size());
            dice[idx] = max(1, dice[idx] - 2);
            bindNext = 0;
            cout << "  你的手被绑住了一瞬。\n";
        }
        lastDice = dice;
        cout << "  骰：";
        for (int d : dice) cout << "[" << d << "] ";
        cout << "\n";

        p.momentum = momentum;
        // 行动
        bool ended = false;
        bool cancelIntent = false, reflectOn = false, armorUsed = false;
        bool firstAtkTurn = true;
        while (!dice.empty() && !ended) {
            vector<string> acts = {"攻击", "格挡", "蓄势", "珍宝", "弃骰", "结束回合"};
            int a = ask(acts);
            if (a == 5) { ended = true; break; }
            if (a == 3) {
                int dummy = 0; bool aw = false, rr = false, rf = false;
                int bon = 0; int usedId = -1; int cb = 0; bool ashToSix = false;
                if (useActiveTreasureBattle(p, used, bon, aw, rr, rf, false, dummy, usedId, cb, ashToSix)) {
                    if (ashToSix && !dice.empty()) {
                        auto it9 = min_element(dice.begin(), dice.end());
                        *it9 = 6;
                        cout << "  一颗骰面被改成了 6。\n";
                    }
                    if (usedId == 6 || usedId == 7 || usedId == 8 || usedId == 9 || usedId == 11) {
                        if (!dice.empty()) {
                            auto it2 = min_element(dice.begin(), dice.end());
                            cout << "  你放下了最小的一颗骰子[" << *it2 << "]。\\n";
                            dice.erase(it2);
                        }
                    }
                    if (bon > 0) momentum = min(5, momentum + bon);
                    if (aw) cancelIntent = true;
                    if (rf) reflectOn = true;
                    if (rr) for (auto& d : dice) d = rnd(p.diceFaces) + 1;
                }
                cout << "  骰：";
                for (int d : dice) cout << "[" << d << "] ";
                cout << "\n";
                continue;
            }
            // 选骰
            vector<string> dl;
            for (int d : dice) dl.push_back("骰 " + to_string(d));
            cout << "  用哪一颗：\n";
            int di = ask(dl);
            int dv = dice[di];
            dice.erase(dice.begin() + di);

            if (a == 0) {
                int dmg = dv + p.atk + momentum - arm - armorTurn;
                if (firstAtkTurn && hasTreasure(p, 1)) dmg += 2;
                firstAtkTurn = false;
                if (dmg < 1) dmg = 1;
                momentum = 0;
                hp -= dmg;
                g_run.dmgDealt += dmg;
                cout << "  它受到 " << dmg << " 点伤。\n";
            } else if (a == 1) {
                block += dv + p.def + (hasTreasure(p, 12) ? 2 : 0);   // 苔甲片
                cout << "  格挡值 " << block << "。\n";
            } else if (a == 2) {
                momentum = min(5, momentum + dv);
                cout << "  势 " << momentum << "。\n";
            } else {
                cout << "  你放下了这颗骰子。\n";
            }
            if (hp <= 0) break;
        }

        if (hp <= 0) break;

        // 敌人结算
        cout << "\n  ";
        if (cancelIntent) {
            cout << "它被影子钉住了。这一下没有落下来。\n";
        } else if (it.dmg > 0) {
            int incoming = it.dmg;
            if (hasTreasure(p, 2)) incoming -= 1;   // 腐叶护符
            // {我想要的} 完美格挡：格挡值恰好等于敌人攻击值 → 受伤 0 且 +1 势。
// 这是我自己定的核心手感规则。
            if (block == it.dmg) {
                ++g_run.perfect;
                cout << "完美格挡。势 +1。\n";
                momentum = min(5, momentum + 1);
                if (hasTreasure(p, 4)) momentum = min(5, momentum + 1);
                if (p.echoRoot) { p.hp = min(p.hpMax, p.hp + 1); cout << "  根须替你合上了一点伤。\n"; }
            } else {
                int dmg = incoming - block;
                if (dmg < 0) dmg = 0;
                if (dmg > 0 && !armorUsed && hasTreasure(p, 3)) { dmg = max(0, dmg - 1); armorUsed = true; }
                if (dmg > 0 && p.hp <= p.hpMax / 4) { dmg = max(0, dmg - 1); cout << "  你伤得太重，它反而收了力。（受伤 −1）\n"; }
                p.hp -= dmg;
                g_run.dmgTaken += dmg;
                cout << "你受到 " << dmg << " 点伤。\n";
                if (reflectOn) { hp -= 4; cout << "  荆棘反伤 4 点。\n"; }
            }
        } else if (it.armor > 0) {
            cout << "它把这一下吃掉了。\n";
        }
        if (it.bind) { bindNext = 1; cout << "  根须缠住了你的手。\n"; }
        if (it.corrode) { corrode = 2; cout << "  有什么在你身体里往下走。\n"; }

        // 状态
        if (corrode > 0) {
            p.hp -= 2;
            --corrode;
            cout << "  侵蚀：你受到 2 点伤。\n";
        }
        if (turn >= 10) {
            int k = turn - 9;
            p.hp -= k;
            cout << "  林子开始收拢。你受到 " << k << " 点伤。\n";
        }

        p.momentum = momentum;
        block = p.keepBlock ? 2 : 0;

        // 二阶段
        if (!phase2 && !p2.empty() && hp <= base.hp / 2) {
            phase2 = true;
            gap();
            show("它停了。\n"
                 "不是攻击停，是里面所有的声音同时停了，像一整片林子同时屏住呼吸。\n"
                 "然后树皮上那些手掌的痕迹，一只一只，转了方向——全都朝内。");
            cout << "  下一回合：" << intentDesc(p2[seq2[0 % seq2.size()]]) << "\n";
        }

        if (p.hp <= 0) {
            if (p.hasSeed) {
                p.hasSeed = false;
                p.hp = 1;
                show("你倒下去的时候，有什么在你胸口裂开了。\n你还站着。");
                continue;
            }
            return false;
        }
    }

    p.momentum = 0;
    if (hp <= 0) {
        gap();
        show(e.death);
        if (p.stashDice) {
            for (int d : lastDice) {
                if ((int)p.stashedDice.size() >= 3) break;
                p.stashedDice.push_back(d);
            }
            if (!p.stashedDice.empty()) cout << "  空骰囊收住了 " << p.stashedDice.size() << " 颗骰子。\n";
        }
        return true;
    }
    return false;
}

// ------------------------------------------------------------
// 战利品
// ------------------------------------------------------------
static void rewardBattle(const EnemyDef& e, Player& p) {
    int rings = (e.trash ? 1 : 2) + (hasTreasure(p, 18) ? 1 : 0);   // 年轮刻痕
    int oldAtk = p.atk;
    p.rings += rings;
    syncAtk(p);
    cout << "\n  年轮 +" << rings << "（" << p.rings << "）\n";
    if (p.atk > oldAtk) cout << "  你变得更硬了一点。（攻击 +" << p.atk << "）\n";

    if (e.trash) {
        ++g_run.trashWin;
        p.hp = min(p.hpMax, p.hp + 2 + (hasTreasure(p, 13) ? 2 : 0));   // 露水袋
        cout << "  你喘了口气，恢复了 2 点伤。\n";
        if (chance(25)) offerTreasure(p, false);
        if (chance(20)) {
            int h = 2 + rnd(3);
            p.hp = min(p.hpMax, p.hp + h);
            cout << "  你恢复了 " << h << " 点伤。\n";
        }
        if (chance(10)) { g_revealNext = true; cout << "  你知道了下一层的形状。\n"; }
    } else if (e.elite) {
        ++g_run.eliteWin;
        p.hp = min(p.hpMax, p.hp + 4);
        cout << "  你靠着树坐下，恢复了 4 点伤。\n";
        offerTreasure(p, false);
        if (chance(30)) { int h = 3 + rnd(3); p.hp = min(p.hpMax, p.hp + h); cout << "  你恢复了 " << h << " 点伤。\n"; }
        if (chance(20)) { g_revealBoss = true; cout << "  你看见了下一个恶敌的形状。\n"; }
    } else {
        ++g_run.bossWin;
        offerTreasure(p, false);
        gainSpecial(p);
        p.hp = min(p.hpMax, p.hp + 6);
        cout << "  你恢复了 6 点伤。\n";
    }
}

// ------------------------------------------------------------
// 幻境
// ------------------------------------------------------------
static string nodeName(NT t);   // 前向声明

// {我想要的} 幻境免费进入、用「幻视」当代价，是我的设计；
// 幻视条数（三层与四层「全珍宝」变体给 2 条）也是我定的。
static void runMirage(Player& p, int layer, vector<string>& seen) {
    ++g_run.mirage;
    show("这里的路不太对。");

    bool pureProfit = false;
    vector<NT> nodes;
    if (layer == 1) {
        nodes = {NT::Trash, NT::Med};
    } else if (layer == 2) {
        nodes = {NT::Treasure, NT::Trash, NT::Med};
        shuffle(nodes.begin(), nodes.end(), g_rng);
    } else if (layer == 3) {
        pureProfit = true;
        nodes = {NT::Med, NT::Med, chance(50) ? NT::Treasure : NT::Trash};
        shuffle(nodes.begin(), nodes.end(), g_rng);
    } else {
        if (chance(50)) { pureProfit = true; nodes = {NT::Treasure, NT::Treasure, NT::Treasure}; }
        else { nodes = {NT::Trash, NT::Trash, NT::Trash}; }
    }

    // 幻视
    vector<int> pool = {0, 1, 2};
    shuffle(pool.begin(), pool.end(), g_rng);
    int n = pureProfit ? 2 : 1;
    vector<int> visions(pool.begin(), pool.begin() + n);

    gap();
    show("你踏进去的一瞬间，林子换了呼吸。");
    {
        string seq = "  这一层幻境有 " + to_string(nodes.size()) + " 步：";
        for (size_t i = 0; i < nodes.size(); ++i) {
            if (i) seq += " / ";
            seq += nodeName(nodes[i]);
        }
        show(seq);
    }
    gap();
    for (int v : visions) {
        if (v == 0) show("幻视 · 迷途：路开始不认你。你走三步，回头，来时的样子已经改过一次。");
        if (v == 1) show("幻视 · 贪影：每捡起一样东西，你身上就轻一点，也凉一点。");
        if (v == 2) show("幻视 · 失真：这一带的东西都把牙齿露在外面。它们不装了。");
    }
    gap();
    int cost = (layer == 1 ? 6 : layer == 2 ? 8 : layer == 3 ? 10 : 12);
    cout << "  要用血把幻视洗掉吗？（每条 " << cost << " 点伤）\n";
    if (ask({"洗掉", "带着它走"}) == 0) {
        if (p.hp > cost) {
            p.hp -= cost;
            visions.clear();
            show("你把手掌贴在树上。树皮吸走了它要的东西。");
        } else {
            show("你现在承受不起这个。");
        }
    }

    // {我修改} 幻视的负面效果原来只在进门时念一句氛围文案，
    // 之后迷途的 DC +2、贪影的扣血、失真的权重变化都看不见。
    // 现在写入全局，状态栏常驻显示，检定里也会标注来源。
    g_visions = visions;
    if (!visions.empty()) {
        for (int v : visions) {
            if (v == 0) p.sceneDcMod += 2;
            if (v == 2) g_distort = true;
        }
        gap();
        for (int v : visions) {
            if (v == 0) show("（幻视生效：幻境内所有检定 DC +2）");
            if (v == 1) show("（幻视生效：幻境内每获得 1 件珍宝，离开时 −3 点伤）");
            if (v == 2) show("（幻视生效：幻境内的冥想更容易抽到风险类事件）");
        }
    }

    int treasureBefore = (int)p.treasures.size();
    bool greedy = false;
    for (int v : g_visions) if (v == 1) greedy = true;
    g_mirage = true;
    for (NT t : nodes) {
        if (p.hp <= 0) break;
        newPage();
        pageHeader(string("幻境 · ") + nodeName(t));
        bool alive = true;
        switch (t) {
            case NT::Trash: {
                vector<const EnemyDef*> cand;
                for (const EnemyDef& e : g_trash) if (e.layer == layer) cand.push_back(&e);
                if (!cand.empty()) {
                    const EnemyDef& e = *cand[rnd((int)cand.size())];
                    if (trashBattle(e, p, true)) rewardBattle(e, p);
                }
                break;
            }
            case NT::Med: runEvent(p, seen, true); break;
            case NT::Treasure: offerTreasure(p, chance(35)); break;
            default: break;
        }
        (void)alive;
        if (greedy) {
            int g = (int)p.treasures.size() - treasureBefore;
            if (g > 0) cout << "  （贪影：已拾 " << g << " 件，离开时 " << g * 3 << " 点伤）\n";
        }
    }
    g_mirage = false;

    int gained = (int)p.treasures.size() - treasureBefore;
    p.sceneDcMod = 0;
    g_distort = false;
    g_visions.clear();

    // 贪影结算
    if (greedy && gained > 0) {
        int dmg = gained * 3;
        p.hp -= dmg;
        cout << "\n  你离开幻境的时候，那些东西一起从你身上收走了 " << dmg << " 点伤。\n";
        if (p.hp < 1) p.hp = 1;
    }
    pauseKey();
}

// ------------------------------------------------------------
// 地图生成
// ------------------------------------------------------------
// {AI生成} 四层地图生成；各层的节点权重与幻境概率照《层级设计》实现
static Level genLayer(int layer) {
    Level L;
    L.index = layer;
    if (layer == 1) {
        L.steps.push_back({{NT::Treasure}});
        L.steps.push_back({{NT::Trash}});
        for (int i = 0; i < 2; ++i) {
            Step s;
            s.branches.push_back(NT::Trash);
            s.branches.push_back(chance(40) ? NT::Mirage : NT::Med);
            L.steps.push_back(s);
        }
        L.steps.push_back({{NT::Treasure}});
    } else if (layer == 2) {
        L.steps.push_back({{NT::Med}});
        int miragePos = chance(75) ? 1 + rnd(3) : -1;
        int forkPos = (miragePos == 1) ? 2 : 1;
        if (forkPos == miragePos) forkPos = 3;
        for (int i = 1; i <= 3; ++i) {
            Step s;
            NT base = chance(50) ? NT::Trash : NT::Treasure;
            if (i == miragePos) {
                s.branches.push_back(NT::Mirage);
                s.branches.push_back(base);
            } else if (i == forkPos) {
                s.branches.push_back(base);
                s.branches.push_back(base == NT::Trash ? NT::Treasure : NT::Trash);
            } else {
                s.branches.push_back(base);
            }
            L.steps.push_back(s);
        }
        L.steps.push_back({{NT::Boss}});
    } else if (layer == 3) {
        L.steps.push_back({{NT::Trash}});
        int miragePos = chance(25) ? 1 + rnd(3) : -1;
        int forkPos = (miragePos == 1) ? 2 : 1;
        for (int i = 1; i <= 4; ++i) {
            Step s;
            NT base = chance(55) ? NT::Trash : NT::Treasure;
            if (i == miragePos) {
                s.branches.push_back(NT::Mirage);
                s.branches.push_back(base);
            } else if (i == forkPos) {
                s.branches.push_back(base);
                s.branches.push_back(base == NT::Trash ? NT::Treasure : NT::Trash);
            } else {
                s.branches.push_back(base);
            }
            L.steps.push_back(s);
        }
    } else {
        bool hasMed = false;
        vector<NT> nodes;
        for (int i = 0; i < 4; ++i) {
            int r = rnd(100);
            NT t = (r < 45) ? NT::Trash : (r < 75 ? NT::Treasure : NT::Med);
            if (t == NT::Med) hasMed = true;
            nodes.push_back(t);
        }
        if (!hasMed) nodes[rnd(4)] = NT::Med;
        int mirageCount = 0;
        for (int i = 0; i < 4; ++i) {
            Step s;
            if (mirageCount < 2 && chance(25)) {
                ++mirageCount;
                s.branches.push_back(NT::Mirage);
                s.branches.push_back(nodes[i]);
            } else if (i == 1 && nodes.size() > 1) {
                s.branches.push_back(nodes[i]);
                s.branches.push_back(chance(50) ? NT::Trash : NT::Treasure);
            } else {
                s.branches.push_back(nodes[i]);
            }
            L.steps.push_back(s);
        }
        L.steps.push_back({{NT::Boss}});

        // 保证四层主路径上至少有一个冥想节点：
        // 否则「开启第五层」的事件可能因为分支被绕开而整局无法触发
        bool hasMedStep = false;
        for (const Step& st : L.steps) {
            if (st.branches.size() == 1 && st.branches[0] == NT::Med) hasMedStep = true;
        }
        if (!hasMedStep) {
            L.steps[3].branches.clear();
            L.steps[3].branches.push_back(NT::Med);
        }
    }
    return L;
}

static string nodeName(NT t) {
    switch (t) {
        case NT::Trash: return "遭遇";
        case NT::Med: return "冥想";
        case NT::Treasure: return "珍宝";
        case NT::Mirage: return "幻境";
        case NT::Boss: return "恶敌";
    }
    return "?";
}

static void showMap(const Level& L, bool reveal) {
    for (size_t i = 0; i < L.steps.size(); ++i) {
        cout << "  步 " << (i + 1) << " / " << L.steps.size() << " ： ";
        bool known = (i <= g_step) || reveal || g_revealAll;
        if (!known) {
            cout << "？";
        } else {
            const Step& s = L.steps[i];
            for (size_t b = 0; b < s.branches.size(); ++b) {
                if (b) cout << "  /  ";
                cout << nodeName(s.branches[b]);
            }
        }
        cout << "\n";
    }
}

// ------------------------------------------------------------
// 节点执行
// ------------------------------------------------------------
static bool resolveNode(NT t, Player& p, vector<string>& seen, bool reveal) {
    switch (t) {
        case NT::Trash: {
            vector<const EnemyDef*> cand;
            for (const EnemyDef& e : g_trash) if (e.layer == g_layer) cand.push_back(&e);
            if (cand.empty()) return true;
            const EnemyDef& e = *cand[rnd((int)cand.size())];
            if (trashBattle(e, p, false)) {
                newPage();
                pageHeader("遭遇 · 胜利");
                show(e.death);
                rewardBattle(e, p);
            } else if (p.hp <= 0) {
                return false;
            }
            break;
        }
        case NT::Med:
            runEvent(p, seen, false);
            break;
        case NT::Treasure:
            offerTreasure(p, chance(35));
            break;
        case NT::Mirage:
            runMirage(p, g_layer, seen);
            break;
        case NT::Boss: {
            const EnemyDef* boss = nullptr;
            for (const EnemyDef& e : g_boss) if (e.layer == g_layer) boss = &e;
            if (!boss) return true;
            if (g_layer == 4 && (p.hasLetter || p.unopenedLetter)) {
                bool done = false;
                for (const string& s3 : seen) if (s3 == "E19") done = true;
                if (!done) {                     // 兜底：走到恶敌前仍未开门，补一次回声
                    newPage();
                    pageHeader("第四层 · 回声");
                    g_forceEvent = "E19";
                    runEvent(p, seen, false);
                }
            }
            if (diceBattle(*boss, p, false)) {
                newPage();
                pageHeader("恶敌 · 胜利");
                show(boss->death);
                rewardBattle(*boss, p);
            } else if (p.hp <= 0) {
                return false;
            }
            break;
        }
    }
    (void)reveal;
    pauseKey();
    return p.hp > 0;
}

// ------------------------------------------------------------
// 结局
// ------------------------------------------------------------
// {我想要的} 五个结局的名字与收束文案来自我的结局草案
static void printEnding(int id, bool holdBreath) {
    cls();
    if (id == 1) {
        rule("结局 · 半途——我停在这里");
        show("林子把你留在了半腰。\n"
             "你听见的最后一个声音是自己数到一半的数——它没有数完，也没有人替它数下去。\n"
             "很久以后，湿苔盖住你，苔上又长出别的东西。\n");
        show("我停在这里。");
    } else if (id == 2) {
        if (holdBreath) {
            rule("结局 · 不可知路——我走到了门口，没有进去");
            show("你屏住呼吸，从那个空的地方走出去。\n"
                 "它一路跟着你走到门口，没有再响。你没有回头，所以你不知道它有没有看你。\n"
                 "出去之后你试着回忆这里的样子，什么也想不起来——你确实来过，只是没有被记住。\n");
            show("我走到了门口，没有进去。");
        } else {
            rule("结局 · 不可知路——它喊过我，我没听见");
            show("你从第一层走到第四层，杀掉了所有挡路的东西。\n"
                 "四层的恶敌倒下之后，根域安静下来。你在原地等了一会儿，等着更深的地方有什么东西出现。\n"
                 "什么也没有出现。你走出去的那条路很平整，平整得像被人修过。\n");
            show("它喊过我，我没听见。");
        }
    } else if (id == 3) {
        rule("结局 · 万物之息——我在万物之间");
        show("手里那封信和那撮灰同时发烫，像两只互相认得的东西。\n"
             "你跟着那个节奏呼吸。\n"
             "吸气时世界收拢，呼气时世界散开。你已经分不清是你在呼吸，还是呼吸在借你通过。\n"
             "最后，所有的数数声在同一个地方停下来了——它们数完了。\n"
             "林子松开你，像松开一件它已经清点过的东西。\n");
        show("我在万物之间。");
    } else if (id == 4) {
        rule("结局 · 往昔可忆——我看见时间舒展");
        show("你回头看走过的路。\n"
             "那些路还在，只是顺序不对了：你先在三层的桥头跳，后来才在桥头助跑；\n"
             "你先听见了心跳，后来才走进根域。\n"
             "所有的时间摊开在你面前，像一张被水泡开的纸。你一件一件看过去，比经历时看得更清楚。\n");
        show("我看见时间舒展。");
    } else {
        rule("结局 · 与我同在——我未曾离去");
        show("你转身，往雾里走。\n"
             "身后有声音跟着走了一段，然后停下。它没有喊你，只是停在那里，像一个站在门口的人。\n"
             "走到外面你才发觉，门槛那边有东西跟着你出来了——不在身上，在别处。\n");
        show("我未曾离去。");
    }
}

static string endingNameTxt(int id, bool holdBreath) {
    if (id == 1) return "半途——我停在这里";
    if (id == 2) return holdBreath ? "不可知路——我走到了门口，没有进去"
                                   : "不可知路——它喊过我，我没听见";
    if (id == 3) return "万物之息——我在万物之间";
    if (id == 4) return "往昔可忆——我看见时间舒展";
    return "与我同在——我未曾离去";
}

static string joinNames(const vector<int>& ids, const vector<TreasureDef>& table) {
    if (ids.empty()) return "无";
    string r;
    for (size_t i = 0; i < ids.size(); ++i) {
        if (i) r += "、";
        r += table[ids[i]].name;
    }
    return r;
}

static string joinSpecialNames(const vector<int>& ids) {
    if (ids.empty()) return "无";
    string r;
    for (size_t i = 0; i < ids.size(); ++i) {
        if (i) r += "、";
        r += g_specials[ids[i]].name;
    }
    return r;
}

// {我想要的} 结算页需求：展示这一局做过什么；统计项清单是我列的
// {AI生成} RunStats 埋点与整屏渲染
static void showSummary(int ending, bool holdBreath, const Player& p) {
    g_showSummary = true;
    g_log.clear();

    auto L = [](const string& t) { cout << t << "\n"; };

    L("  =================  结  算  =================");
    L("");
    {
        string head = "  结局：" + endingNameTxt(ending, holdBreath);
        if (ending == 3) head += "　（TRUE END）";
        L(head);
    }
    L("");

    L("  ── 走过的路 ──");
    const char* names[] = {"", "第一层", "第二层", "第三层", "第四层"};
    bool anyRoute = false;
    for (int l = 1; l <= 4; ++l) {
        if (g_run.route[l].empty()) continue;
        anyRoute = true;
        string row = string("  ") + names[l] + "　";
        for (size_t i = 0; i < g_run.route[l].size(); ++i) {
            if (i) row += " → ";
            row += g_run.route[l][i];
        }
        L(row);
    }
    if (!anyRoute) L("  （这一局没有走完任何一层）");
    L("");

    L("  ── 交手 ──");
    {
        ostringstream o;
        o << "  遭遇 " << g_run.trashWin + g_run.pushback << " 场：胜 " << g_run.trashWin
          << "，击退 " << g_run.pushback
          << " ｜ 精英 " << g_run.eliteWin << " 场 ｜ 恶敌 " << g_run.bossWin << " 场";
        L(o.str());
    }
    {
        ostringstream o;
        o << "  造成伤害 " << g_run.dmgDealt << " ｜ 承受伤害 " << g_run.dmgTaken
          << " ｜ 完美格挡 " << g_run.perfect << " 次";
        L(o.str());
    }
    L("");

    L("  ── 事件 ──");
    {
        ostringstream o;
        o << "  触发 " << g_run.events << " 个 ｜ 检定 " << g_run.checks
          << " 次，成功 " << g_run.checkOk << " ｜ 进入幻境 " << g_run.mirage << " 次";
        L(o.str());
    }
    {
        ostringstream o;
        o << "  记痕：慈 " << p.mercy << " ｜ 断 " << p.sever;
        L(o.str());
    }
    L("");

    L("  ── 收获 ──");
    {
        ostringstream o;
        o << "  年轮 " << p.rings << " → 攻击 " << p.atk << " ｜ 伤 " << p.hp << "/" << p.hpMax;
        L(o.str());
    }
    L("  珍宝：" + joinNames(p.treasures, g_treasures));
    L("  行囊：" + joinSpecialNames(p.bag));
    {
        string f = "  古老密信：";
        f += (p.hasLetter ? "持有" : "无");
        f += " ｜ 古老灰烬：";
        f += (p.hasAsh ? "持有" : "无");
        f += " ｜ 第五层：";
        f += (p.fifthOpen ? "已开启" : "未开启");
        L(f);
    }
    L("");
    L("  ===========================================");

    renderFrame();
    if (getenv("ZRZ_BOT")) { g_showSummary = false; return; }
    uiPrompt("  （回车退出）");
    {
        string dummy;
        if (!getline(cin, dummy)) { g_showSummary = false; return; }
    }
    g_showSummary = false;
}

static int fifthLayer(Player& p) {
    cls();
    rule("第五层");
    show("这里是空的。\n"
         "没有树，没有雾，没有路。\n"
         "只有呼吸——很多人的呼吸，或者很多个你的呼吸，从四面八方慢慢合上。\n"
         "你站在空的正中央，忽然明白这一路所有的声音为什么都在数数：它们在数你。");
    gap();
    while (true) {
        bool canBreathe = p.hasLetter && p.hasAsh;
        bool canLook = p.mercy >= 2;
        bool canLeave = p.sever >= 2;
        vector<string> opts;
        opts.push_back(canBreathe ? "呼吸" : "呼吸（你听不见那个节奏）");
        opts.push_back(canLook ? "回望" : "回望（你还没有可以回望的东西）");
        opts.push_back(canLeave ? "离去" : "离去（你没有什么可以带走）");
        opts.push_back("屏息");
        int c = ask(opts);
        if (c == 0) {
            if (canBreathe) return 3;
            show("你听不见那个节奏。");
            pauseKey();
        } else if (c == 1) {
            if (canLook) return 4;
            show("你还没有可以回望的东西。");
            pauseKey();
        } else if (c == 2) {
            if (canLeave) return 5;
            show("你没有什么可以带走。");
            pauseKey();
        } else {
            return 2;
        }
    }
}

static string layerTitle(int layer) {
    switch (layer) {
        case 1: return "第一层 · 腐叶林";
        case 2: return "第二层 · 雾苔沼泽";
        case 3: return "第三层 · 石苔回廊";
        case 4: return "第四层 · 母树根域";
        default: return "第五层";
    }
}

// ------------------------------------------------------------
// 主流程
// ------------------------------------------------------------
// {AI生成} 主流程：四层循环 → 第五层判定 → 结局 → 结算
// 作者水印：编进二进制，可用 --about / --version 查看
static const char* const kAuthorWatermark = "ZRZ-YEBING-2026-7F3A9C2D";

static void printAbout() {
    SetConsoleOutputCP(CP_UTF8);
    cout << "自然之息 · 作者：YEBING · 版本 1.1.0\n";
    cout << "Copyright (c) 2026 YEBING. All rights reserved.\n";
    cout << "本项目为课程原创作品，未经许可禁止复制、传播或改编。\n";
    cout << "水印：" << kAuthorWatermark << "\n";
}

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        string a = argv[i];
        if (a == "--about" || a == "--version" || a == "-v") {
            printAbout();
            return 0;
        }
    }
    uiInit();
    initRng();
    buildTreasures();
    buildSpecials();
    buildEnemies();
    buildEvents();

    cls();
    cout << "\n\n";
    show("            自 然 之 息");
    show("     一局。四层。你只有一次呼吸。");
    show("            作者：YEBING");
    gap();
    ask({"进入林子"});

    Player p;
    g_player = &p;
    vector<string> seen;
    int ending = 0;
    bool holdBreath = false;

    // 开发用捷径：ZRZ_DEV=1 时直接跳到第五层，便于测试结局
    // {我想要的} 开发捷径：设 ZRZ_DEV=1 直接跳第五层，方便演示四个结局
    bool dev = getenv("ZRZ_DEV") != nullptr;
    if (dev) {
        p.hasLetter = true; p.hasAsh = true; p.fifthOpen = true;
        p.mercy = 2; p.sever = 2; p.rings = 9; syncAtk(p);
    }

    for (int layer = 1; layer <= 4 && ending == 0 && !dev; ++layer) {
        g_layer = layer;
        Level L = genLayer(layer);
        cls();
        rule(layerTitle(layer));
        g_step = 0;
        g_revealAll = (layer == 1);        // 教学层全程可见，其余层未到达的节点显示「？」
        g_curLevel = &L;
        showMap(L, g_revealAll);
        pauseKey();

        for (size_t i = 0; i < L.steps.size(); ++i) {
            g_step = i;
            Step& s = L.steps[i];
            NT chosen = s.branches[0];
            string stepInfo = layerTitle(layer) + " · 步 " + to_string(i + 1) + " / " + to_string(L.steps.size());
            if (s.branches.size() == 2) {
                newPage();
                pageHeader(stepInfo + " · 岔路");
                vector<string> opts;
                for (NT t : s.branches) opts.push_back(nodeName(t));
                int c = ask(opts);
                chosen = s.branches[c];
            }
            newPage();
            pageHeader(stepInfo + " · " + nodeName(chosen));
            if (layer >= 1 && layer <= 4) g_run.route[layer].push_back(nodeName(chosen));
            if (!resolveNode(chosen, p, seen, g_revealAll)) { ending = 1; break; }
        }
        if (ending) break;

        if (layer < 4) {
            p.hpMax += 3;
            p.hp = min(p.hpMax, p.hp + 6);
            cout << "\n  你从这一层走了出去。\n";
            cout << "  最大伤 +3（" << p.hpMax << "），恢复了 6 点伤。\n";
            pauseKey();
        }
    }

    if (ending == 0) {
        if (!p.fifthOpen) {
            ending = 2;
        } else {
            ending = fifthLayer(p);
            holdBreath = (ending == 2);
        }
    }

    // 结局 → 结算
    cls();
    printEnding(ending, holdBreath);
    pauseKey();
    showSummary(ending, holdBreath, p);
    if (getenv("ZRZ_STATS")) {
        FILE* f = fopen("stats.txt", "ab");
        if (f) {
            fprintf(f, "ending=%d hp=%d/%d atk=%d rings=%d mercy=%d sever=%d letter=%d ash=%d fifth=%d layer=%d\n",
                    ending, p.hp, p.hpMax, p.atk, p.rings, p.mercy, p.sever,
                    (int)p.hasLetter, (int)p.hasAsh, (int)p.fifthOpen, g_layer);
            fclose(f);
        }
    }
    return 0;
}
