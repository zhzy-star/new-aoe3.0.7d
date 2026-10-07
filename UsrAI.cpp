#include "UsrAI.h"
#include<set>
#include <iostream>
#include<unordered_map>
#include<list>
#include <cstdlib>

using namespace std;
tagGame tagUsrGame;
ins UsrIns;
/*##########DO NOT MODIFY THE CODE ABOVE##########*/

#include "MainWidget.h"     // 只为了拿 g_mainWidget / GameOverBroadCast（收尾用，不改别的文件）

// ===== 游戏结束收尾 =====
// 结束流程是 MainWidget::HandleGameOver() -> exit(0)：不做栈展开、也不停 AI 线程，
// 于是全局对象/Qt 收尾时 AI 线程还在跑、还在读写全局数据，容易在收尾阶段报 fatal。
// 只能在 UsrAI.cpp 里补：挂上"游戏结束"广播，在 exit(0) 之前把本 AI 线程停干净，
// 并让 processData 之后直接返回，不再碰任何引擎数据。
static bool g_usrAI_over = false;       // 结束时置位：processData 变成空转
static bool g_usrAI_hooked = false;     // 只挂一次广播

static void usrAI_onGameOver(){
    g_usrAI_over = true;
    if (g_mainWidget != nullptr){
        AI* me = g_mainWidget->getUsrAI();
        if (me != nullptr){
            me->stopProcessing();       // 置停止位并唤醒
            me->wait(500);              // 有界等待，把这条线程在线程销毁前收掉
        }
    }
}

tagInfo info;
int my_map[100][100];
int center_x, center_y = 0, center_SN;
int stock_advance = 0;      // 仓库科技全部升完 = 1（之前不主动进攻）
enum stage{STAGE_FIRST, STAGE_SECOND, STAGE_THIRD};
stage now_stage = STAGE_FIRST;

// 进攻状态：先记录敌情，再在"敌方营地向市镇中心退 RALLY_BACKOFF 格"的线上集结，
// 人齐了才统一进攻；没集结好就挨打就先后撤把兵骗出来，再一起打。
static const int ASSAULT_MIN_ARMY = 12;
static const int RALLY_BACKOFF = 28;      // 集结点：敌营往我方市镇中心方向退这么多格
static const int RALLY_STAGE_EXTRA = 4;   // 第三阶段集结先在待命线：进攻线再往我方退这么多格
static const int RETREAT_STEP = 6;       // 没集结好又挨打时，一次往后撤多少格
static const int RALLY_ADVANCE_STEP = 4;  // 清掉一波兵线后，集结点往敌营方向挪几格
static const int RALLY_SEARCH_R = 12;      // 集结点前移的搜索半径上限（格）：2..4 一圈圈往外找
static const int RALLY_STOP_DIST = 6;     // 集结点最多压到离敌营这么近，再近就直接打营
static const int LINE_CLEAR_MS = 600;    // 连续这么久不接敌，才算这条兵线清空了
static const int RALLY_ADVANCE_MS = 400; // 清空之后，每这么久把集结点往前挪一步
static const int RALLY_WAIT_MS = 2000;   // 集结最多等这么久，再等不出来就按现状推进（防卡死）
static const double BAIT_SIGHT_R = 16.0;  // 队长这个范围内看到敌兵 = "来兵了"，立刻后撤
static const double PROBE_ARRIVE_R = 4.0; // 探针走到离目标这么近，就算"摸到武器场了"
static bool probe_line_clear = false;     // 探针一路摸到武器场、全程没遇到兵线 -> 兵线清空
static bool enemy_line_alive = false;     // 当前这条兵线还在不在
static bool enemy_wave_cleared = false;   // 至少打空过一波兵线（探针确认或计时判定），且之后没再来新兵线
static int enemy_line_clear_frame = -1;   // 不接敌是从哪一帧开始的
static int rally_advance_frame = -1;      // 上一次把集结点前移的帧（-1 = 清空后重新计时）
static int rally_begin_frame = -1;        // 这一轮集结是从哪一帧开始的
static bool assault_started = false;
static int last_enemy_contact_x = -1;
static int last_enemy_contact_y = -1;
static int last_enemy_contact_frame = -1;
static int rally_x = -1;
static int rally_y = -1;
static int rally_target_x = -1;
static int rally_target_y = -1;
// 探路锁定的本轮最终目标（看到敌方武器场后就是武器场）：定下来就不再改。
static int scout_dd_x = -1, scout_dd_y = -1;

// ===== 本轮简化：开环集结/后撤/前进 =====
// 集结点只用一个点：全队朝同一个集结点各下一条命令，之后只统计"到没到半径内"。
static const double GATHER_RATIO = 0.60;        // 到位比例：至少这么多参战兵靠拢集结点
static const int OPEN_LOOP_STUCK_LIMIT = 120;   // 开环移动：原地不动这么多帧算卡住
static const int SIEGE_REAR_DIST = 4;           // 投石车压在队伍最后方的格数（调参用）
// 进攻状态机（要求 2/3：后撤、集结区前进都做成开环，只发一条命令）
enum AttackPhase { AP_SEEK, AP_GATHER, AP_ADVANCE, AP_RETREAT, AP_FIGHT };
static AttackPhase attack_phase = AP_SEEK;
static bool retreat_latched = false;            // 这一波敌情是否已经后撤过（防止反复进后撤）
static int retreat_x = -1, retreat_y = -1;      // 开环后撤的落点

// ===== 勾引（bait-and-retreat）=====
// 前进/接敌之后，一旦"看到兵线 + 有参战兵受伤"：近战兵后撤 LURE_RETREAT_STEP 格诱敌，
// 远程兵种（含投石车）不跟着退、一直进攻。
static const int LURE_RETREAT_STEP   = 2;       // 勾引后撤：近战往后撤几格
static const double LURE_MELEE_RATIO = 0.75;    // 只派这么多比例的近战去勾引，其余近战继续进攻
static const int LURE_COOLDOWN_MS    = 400;    // 两次勾引之间至少隔这么久
static const int LURE_HURT_WINDOW_MS = 200;    // 这么久内有人掉过血才算"受伤"
static int    lure_frame          = -100000;    // 上一次勾引的帧
static int    last_hurt_frame     = -100000;    // 最近一次有参战兵掉血的帧
static const int PRIEST_GUARD_HURT_MS = 2000;   // 祭司挨打后这么久内，全队优先秒那个打他的人
static int    priest_hurt_frame   = -100000;    // 祭司最近一次掉血的帧
static const int RETREAT_MAX_MS   = 500;        // 后撤最多持续这么久，到点强制转进攻（防卡死）
static int    retreat_begin_frame = -1;         // 本次后撤从哪一帧开始
static double retreat_arrive_r    = -1.0;       // 后撤"到位"半径（<0 = 用 COHESION_R）
static unordered_map<int, int> blood_watch;     // SN -> 上一帧血量

// 每帧记一次血量，谁掉血就记下帧号：
//   参战兵（不含祭司/投石车）受伤 -> 勾引用；祭司受伤 -> 保卫祭司用。
static void update_blood_watch(){
    for (const tagArmy& army : info.armies){
        if (army.Blood <= 0) continue;
        auto it = blood_watch.find(army.SN);
        const bool dropped = (it != blood_watch.end() && army.Blood < it->second);
        if (army.Sort == AT_PRIEST){
            if (dropped) priest_hurt_frame = info.GameFrame;    // 祭司挨打了 -> 保卫祭司
        }else if (army.Sort != AT_STONE_THROWER){
            if (dropped) last_hurt_frame = info.GameFrame;      // 其它参战兵受伤 -> 勾引
        }
        blood_watch[army.SN] = army.Blood;
    }
}
static bool someone_hurt_recently(){
    return (info.GameFrame - last_hurt_frame) * TimePerFrame <= LURE_HURT_WINDOW_MS;
}

// 开环移动原语、投石车后压：实现在后面，这里先声明（要求 1 和 4 是独立可复用函数）
static void open_loop_move_to(tagArmy& army, int tx, int ty, bool retry_on_stuck);
static void siege_keep_rear(const tagArmy* leader, int anchor_x, int anchor_y);
static bool army_in_position(int x, int y, bool require_idle, double radius = -1.0);
static int  nearest_visible_enemy(const tagArmy* leader, int& ex, int& ey);

// 拉扯突击者：一次只保留一个，回到初始位置后才恢复为普通战斗单位。
static int skirmisher_sn = -1;
static int skirmisher_home_x = -1;
static int skirmisher_home_y = -1;
static bool skirmisher_retreating = false;
static bool skirmisher_done = false;
static int skirmisher_last_command_frame = -100000;
static std::vector<int> attack_guard_sn;
static std::vector<int> tank_assigned_sn;   // 本帧被派去敌箭塔下扛伤的近战（护卫别再拉走他们）

std::vector<tagFarmer>idleFarmer;
std::vector<tagFarmer>collectFarmer;
std::vector<tagFarmer>huntFarmer;
std::vector<tagFarmer>cutFarmer;
std::vector<tagFarmer>stoneFarmer;
std::vector<tagFarmer>goldFarmer;
std::vector<tagFarmer>buildFarmer;

UsrAI ai;


// 安全函数--用于不越界
int safe(int x) {
    if (x >= 100) return 99;
    if (x < 0)    return 0;
    return x;
}
double safe(double x) {
    if (x >= 3534.3) return 3534.3;
    if (x < 0)    return 0;
    return x;
}
// 各类建筑的占地格数：mmap 铺图、"离建筑远一点"的判断共用这一套口径
static int building_block_size(int type){
    switch (type){
    case BUILDING_CENTER:
    case BUILDING_FARM:
    case BUILDING_ARMYCAMP:
    case BUILDING_MARKET:
    case BUILDING_STOCK:
    case BUILDING_GRANARY:
    case BUILDING_STABLE:
    case BUILDING_RANGE:
    case BUILDING_COLLAGE:
        return 3;
    case BUILDING_HOME:
    case BUILDING_ARROWTOWER:
        return 2;
    default:
        return 0;
    }
}
// 功能函数
void mmap(){
    memset(my_map, 0, sizeof(my_map));
    for (tagBuilding& building : info.buildings){
        my_map[building.BlockDR][building.BlockUR] = 100;
        if (building.Type == BUILDING_CENTER){
            center_x = building.BlockDR;
            center_y = building.BlockUR;
            center_SN = building.SN;
        }
        int k = building_block_size(building.Type);
        for (int i = 0; i < k; i++){
            for (int j = 0; j < k; j++){
                my_map[building.BlockDR+i][building.BlockUR+j] += building.Type;
            }
        } // 建筑有占地面积，而遍历只能遍历到左上角
    }
    // 资源要按"占地"标记，不能只标左上角一格：引擎里不同资源占的格数不一样
    // （bush 1 格；树/石/金/鱼 2×2，见 Animal::setAttribute 里 ANIMAL_FOREST 的
    // BlockSizeLen=SIZELEN_SMALL 和 StaticRes::setAttribute）。AI 拿到的 tagResource
    // 没有 BlockSizeLen，而且单树和森林都报成 RESOURCE_TREE，所以按类型保守取：
    // 树/石/金/鱼按 2×2 标，其余（bush、会动的鹿/象/狮）按 1 标——宁可多绕开一格，
    // 也别让落点踩进森林/矿脉里（那样引擎过不去，集结时就会卡住）。
    for (tagResource& resource: info.resources){
        int k = 1;
        switch (resource.Type){
        case RESOURCE_TREE: case RESOURCE_STONE:
        case RESOURCE_GOLD: case RESOURCE_FISH:
            k = 2; break;
        default:
            k = 1; break;
        }
        for (int i = 0; i < k; i++){
            for (int j = 0; j < k; j++){
                my_map[safe(resource.BlockDR + i)][safe(resource.BlockUR + j)] = 200;
            }
        }
    }
    for (tagFarmer& farmer: info.farmers){
        my_map[farmer.BlockDR][farmer.BlockUR] = 300;
    }
    for (tagArmy& army: info.armies){
        my_map[army.BlockDR][army.BlockUR] = 400;
    }
}
// 从 (a, b) 开始，由近到远（BFS 螺旋）查找 k*k 的空地，返回 1 表示找到，0 表示未找到
int find_land(int a, int b, int& x, int& y, int k) {
    const int N = 100;
    const int W = k + 2;   // 保持你原来的检查范围

    // visited 防止重复入队（static 避免每次分配）
    static bool vis[N][N];
    memset(vis, 0, sizeof(vis));

    std::queue<std::pair<int,int>> q;
    q.push({a, b});
    vis[a][b] = true;
    const int dx[4] = {1, -1, 0, 0};
    const int dy[4] = {0, 0, 1, -1};

    while (!q.empty()) {
        std::pair<int,int> p = q.front();
        int ci = p.first;
        int cj = p.second;
        q.pop();
        // 检查以 (ci, cj) 为左上角的 W x W 区域
        // 用 safe 保证不越界，同时记录实际访问过的坐标，避免边缘重复
        int flag = 0;
        int height = (*info.theMap)[safe(ci)][safe(cj)].height;
        for (int m = ci; m < ci + W && flag == 0; m++) {
            for (int n = cj; n < cj + W; n++) {
                int sm = safe(m);
                int sn = safe(n);
                // 如果 safe 后坐标与原始坐标不同，说明越界了
                // 原代码会把它当成边缘格子，这里保持一致：直接判失败更安全
                if (sm != m || sn != n) {
                    flag = -1;
                    break;
                }
                if ((*info.theMap)[sm][sn].type != MAPPATTERN_GRASS) {
                    flag = -1;
                    break;
                }
                if ((*info.theMap)[sm][sn].height != height) {
                    flag = -1;
                    break;
                }
                if (my_map[sm][sn] != 0) {
                    flag = -1;
                    break;
                }
            }
        }
        if (flag == 0) {
            x = ci + 1;
            y = cj + 1;
            return 1;
        }
        // 向外扩展一层
        for (int d = 0; d < 4; d++) {
            int ni = ci + dx[d];
            int nj = cj + dy[d];
            if (ni >= 0 && nj >= 0 && ni < N && nj < N && !vis[ni][nj]) {
                vis[ni][nj] = true;
                q.push({ni, nj});
            }
        }
    }
    return 0;
}
double find_distance(int x1, int y1, int x2, int y2){
    return sqrt((x1 - x2)*(x1 - x2) + (y1 - y2)*(y1 - y2));
}
int count_building(int type){
    int count = 0;
    for (tagBuilding& building : info.buildings){
        if (building.Type == type && building.Percent >= 100){
            count++;
        }
    }
    return count;
}
int count_building2(int type){
    int count = 0;
    for (tagBuilding& building : info.buildings){
        if (building.Type == type){
            count++;
        }
    }
    return count;
}
// 搜索半径：资源采集 25 格、defend() 反击敌人 50 格
static const double RESOURCE_SEARCH_R = 25.0;
static const double DEFEND_SEARCH_R   = 60.0;

// 资源是否在搜索范围内：离市镇中心的距离超过 RESOURCE_SEARCH_R 格返回 false，以内返回 true。
// 用于 collect_fruit / hunt_gazelle，限制采集和狩猎时搜索资源的范围。
bool is_restricted(tagResource r){
    return find_distance(center_x, center_y, r.BlockDR, r.BlockUR) <= RESOURCE_SEARCH_R;
}

// 敌方兵种是否在反击范围内：离市镇中心超过 DEFEND_SEARCH_R 格返回 false，以内返回 true。
// 用于 defend()：防守时只打靠近市镇中心的敌人，队伍不会被远处露头的敌人钓走。
bool is_restricted(tagArmy a){
    return find_distance(center_x, center_y, a.BlockDR, a.BlockUR) <= DEFEND_SEARCH_R;
}

int find_object(int x, int y, int type, int flag, bool restrict = false){
    // flag -- 如果为1则不考虑资源血量，如果为0则只杀有血量的
    // restrict -- 为 true 时只在"离市镇中心 RESOURCE_SEARCH_R 格以内"的资源里找
    int f = 0;
    double distance;
    int aim_SN = -1;
    for (tagResource& resource : info.resources){
        if (restrict && !is_restricted(resource)) continue;
        if (resource.Type == type && (flag || resource.Blood > 0)){
            if (!f){
                distance = find_distance(x, y, resource.BlockDR, resource.BlockUR);
                aim_SN = resource.SN;
                f = 1;
            }else{
                if (find_distance(x, y, resource.BlockDR, resource.BlockUR) < distance){
                    distance = find_distance(x, y, resource.BlockDR, resource.BlockUR);
                    aim_SN = resource.SN;
                }
            }
        }
    }
    return aim_SN;
}
static std::unordered_map<int, int> recycle_wait;
// 回收资源函数
void recycle(tagFarmer farmer, int aim_sn){
    auto it = recycle_wait.find(farmer.SN);
    // 1) 第一次引入这个村民：先下令，计数从 0 开始
    if (it == recycle_wait.end()){
        ai.HumanAction(farmer.SN, aim_sn);
        recycle_wait[farmer.SN] = 0;
        return;
    }

    // 2) 命令已生效（目标就是它当前的工作对象），不再重复
    if (farmer.WorkObjectSN == aim_sn){
        it->second = 0;     // 重新开一个窗口，留着继续盯，以后被打断还能补发
        return;
    }

    // 3) 还没生效：每帧 +1，满 20 帧补发一次并重新计数
    if (++it->second >= 20){
        ai.HumanAction(farmer.SN, aim_sn);
        it->second = 0;
    }
}

// 农民对齐函数
void refreshOneList(std::vector<tagFarmer>& list){
    for (auto it = list.begin(); it != list.end(); ){
        auto current = std::find_if(info.farmers.begin(), info.farmers.end(),
            [&](const tagFarmer& farmer){ return farmer.SN == it->SN; });
        if (current == info.farmers.end()){
            it = list.erase(it);
        } else {
            *it = *current;
            ++it;
        }
    }
}
void refreshFarmerList(){
    // 1. 更新各列表
    refreshOneList(idleFarmer);
    refreshOneList(huntFarmer);
    refreshOneList(collectFarmer);
    refreshOneList(cutFarmer);
    refreshOneList(stoneFarmer);
    refreshOneList(goldFarmer);
    refreshOneList(buildFarmer);

    // 2. 把新出现、不在任何列表里的农民加入 idleFarmer
    for (tagFarmer& farmer : info.farmers){
        bool found = false;
        std::vector<std::vector<tagFarmer>*> lists = {
            &idleFarmer, &huntFarmer, &collectFarmer,
            &cutFarmer, &stoneFarmer, &goldFarmer, &buildFarmer
        };
        for (auto* v : lists){
            for (auto& f : *v){
                if (f.SN == farmer.SN){ found = true; break; }
            }
            if (found) break;
        }
        if (!found){
            idleFarmer.push_back(farmer);
        }
    }
}

// 农民动作函数
// 记录所有羚羊尸体（Blood<=0），并求出到所有尸体距离之和最小的坐标（几何中位数）
// 该坐标是地图上的任意坐标，不一定落在尸体格子上
// 返回 1 表示找到尸体并写回 (cx, cy)；返回 0 表示当前没有羚羊尸体，此时 (cx, cy) 保持不变
int find_corpse_center(int& cx, int& cy){
    std::vector<std::pair<int, int>> corpses;
    for (tagResource& resource : info.resources){
        if (resource.Type == RESOURCE_GAZELLE && resource.Blood <= 0){
            corpses.push_back({resource.BlockDR, resource.BlockUR});
        }
    }
    if (corpses.empty()){
        return 0;
    }
    // 先取平均值作为迭代初值
    double px = 0, py = 0;
    for (size_t i = 0; i < corpses.size(); i++){
        px += corpses[i].first;
        py += corpses[i].second;
    }
    px /= corpses.size();
    py /= corpses.size();
    // Weiszfeld 迭代逼近几何中位数（即离所有尸体最近的那个点）
    for (int iter = 0; iter < 50; iter++){
        double sw = 0, sx = 0, sy = 0;
        for (size_t i = 0; i < corpses.size(); i++){
            double dx = px - corpses[i].first;
            double dy = py - corpses[i].second;
            double d = sqrt(dx*dx + dy*dy);
            if (d < 1e-6) d = 1e-6;          // 迭代点正好压在尸体上，直接用该尸体坐标
            double w = 1.0 / d;
            sw += w;
            sx += w * corpses[i].first;
            sy += w * corpses[i].second;
        }
        double nx = sx / sw, ny = sy / sw;
        bool converged = (fabs(nx - px) < 1e-3 && fabs(ny - py) < 1e-3);
        px = nx;
        py = ny;
        if (converged) break;
    }
    cx = (int)(px + 0.5);
    cy = (int)(py + 0.5);
    return 1;
}
enum huntState{
    HUNT_IDLE,
    HUNT_MOVING,
    HUNT_READY,
    HUNT_ATTACKING,
    HUNT_DONE
};
huntState hunt_state = HUNT_IDLE;
int hunt_target_sn = 0;
int hunt_final = 0;
void hunt_gazelle(int num){
    if (num < 0){
        return;
    }
    // 扫描羚羊
    int gazelle_flag = 0;
    int gazelle_alive_flag = 0;
    tagResource* gazelle = nullptr;

    for (tagResource& resource : info.resources){
        if (resource.Type == RESOURCE_GAZELLE && is_restricted(resource)){
            gazelle_flag = 1;
            hunt_final = 0;
            gazelle = &resource;
            if (resource.Blood > 0){
                gazelle_alive_flag = 1;
                break;
            }
        }
    }
    // 没有羚羊 -> 猎手全部退回空闲, 归还资源
    static int stock_SN = center_SN;
    if (gazelle_flag == 0){
        if (!hunt_final){
            hunt_final = 1;
            ai.DebugText("羚羊已经清空");
        }
        if (!huntFarmer.empty()){
            for (tagFarmer& farmer : huntFarmer){   // 注意：遍历 huntFarmer
                if (farmer.Resource != 0){
                    recycle(farmer, stock_SN);
                }else{
                    idleFarmer.push_back(farmer);
                    huntFarmer.erase(
                        std::remove_if(huntFarmer.begin(), huntFarmer.end(),
                            [&farmer](const tagFarmer& f) { return f.SN == farmer.SN; }),
                        huntFarmer.end()
                    );
                }
            }
        }
        return;
    }

    // 调整猎手数量到 num
    while ((int)huntFarmer.size() < num && !idleFarmer.empty()){
        huntFarmer.push_back(idleFarmer.back());
        idleFarmer.pop_back();
    }
    while ((int)huntFarmer.size() > num && !huntFarmer.empty()){
        idleFarmer.push_back(huntFarmer.back());
        huntFarmer.pop_back();
    }
    if (huntFarmer.empty()) return;

    // 有限状态机检测
    switch (hunt_state) {
    case HUNT_IDLE:{ // 空闲状态，等待人齐
        if ((int)huntFarmer.size() >= 2){
            hunt_state = HUNT_MOVING;
            ai.DebugText("HUNT_MOVING");
            for (tagFarmer& farmer : huntFarmer){
                if (farmer.NowState != HUMAN_STATE_WALKING){
                    ai.HumanMove(farmer.SN, gazelle->DR, gazelle->UR);
                }
            }
        } // 人齐之后下一个状态
        return;
    }
    case HUNT_MOVING:{ // 移动状态，等待到达
        int count = 0;
        for (tagFarmer& farmer : huntFarmer){
            int dx = farmer.BlockDR - gazelle->BlockDR;
            int dy = farmer.BlockUR - gazelle->BlockUR;
            if (dx*dx + dy*dy < 30){
                count++;
            }
        } // 人停下来了且距离到位进入下一个状态
        if (count >= 2){
            hunt_state = HUNT_READY;
            ai.DebugText("HUNT_READY");
        }
        return;
    }
    case HUNT_READY:{ // 准备就绪，开始屠杀
        hunt_target_sn = find_object(huntFarmer.front().BlockDR, huntFarmer.front().BlockUR, RESOURCE_GAZELLE, 0, true);
        if (hunt_target_sn != -1){
            for (tagFarmer& farmer : huntFarmer){      // 注意：遍历 huntFarmer
                ai.HumanAction(farmer.SN, hunt_target_sn);
            }
        }
        hunt_state = HUNT_ATTACKING;
        ai.DebugText("HUNT_ATTACKING");
        return;
    }
    case HUNT_ATTACKING:{
        if (gazelle_alive_flag == 0){
            hunt_state = HUNT_DONE;
            ai.DebugText("HUNT_DONE");
            return;
        } // 当全部杀掉时，建仓库采集
        int aim_blood = 0;
        if (hunt_target_sn != -1){
            for (tagResource& resource : info.resources){
                if (resource.SN == hunt_target_sn){
                    aim_blood = resource.Blood;
                    break;
                }
            }
        }
        if (aim_blood == 0){
            hunt_state = HUNT_READY;
            ai.DebugText("HUNT_READY");
            return;
        } // 当杀掉一个时，切换下一个羚羊
        return;
    }
    case HUNT_DONE:{
        if (gazelle_alive_flag){
            hunt_state = HUNT_IDLE;
            ai.DebugText("HUNT_IDLE");
            return;
        }
        int stock_num = count_building(BUILDING_STOCK);
        if (stock_num < 2){
            int stock_x = 0, stock_y = 0;
            // 默认起点：记录到的羚羊位置
            int gazelle_x = gazelle->BlockDR, gazelle_y = gazelle->BlockUR;
            // 取所有羚羊尸体的中心点（到所有尸体距离之和最小的坐标），作为造仓库的起点
            find_corpse_center(gazelle_x, gazelle_y);
            if (count_building2(BUILDING_STOCK) < 2){
                if (find_land(gazelle_x, gazelle_y, stock_x, stock_y, 3) && info.Wood >= BUILD_STOCK_WOOD){
                    // 第一个猎手去建仓库（注意传 SN）
                    ai.HumanBuild(huntFarmer.back().SN, BUILDING_STOCK, stock_x, stock_y);
                    buildFarmer.push_back(huntFarmer.back());
                    huntFarmer.pop_back();
                }
            }
            // 第二个猎手去刚建的仓库干活（如果有第二个人）
            if (huntFarmer.size() >= 1 && buildFarmer.size() < 3){
                for (tagBuilding& building : info.buildings){
                    if (building.Type == BUILDING_STOCK && building.Percent < 100){
                        stock_SN = building.SN;
                        ai.HumanAction(huntFarmer.back().SN, building.SN);  // 注意 .SN
                        buildFarmer.push_back(huntFarmer.back());
                        huntFarmer.pop_back();
                        break;
                    }
                }
            }
        }
        if (stock_num == 2){
            while (buildFarmer.size() > 1){
                idleFarmer.push_back(buildFarmer.back());
                buildFarmer.pop_back();
            }
        }
        for (tagFarmer& farmer : huntFarmer){
            if (farmer.NowState == HUMAN_STATE_IDLE){
                ai.HumanAction(farmer.SN, find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_GAZELLE, 1, true));
            }
        }
        return;
    }
    }
}
int collect_final = 0;
void collect_fruit(int num){
    // 检查是否还有浆果（浆果丛采完后会被地图直接删掉），顺便数一下还剩几丛
    int fruit_flag = 0;
    int bush_cnt = 0;
    for (tagResource& resource : info.resources){
        if (resource.Type == RESOURCE_BUSH && is_restricted(resource)){
            fruit_flag = 1;
            bush_cnt++;
            collect_final = 0;
        }
    }
    int granary_SN = center_SN;
    for (tagBuilding& building : info.buildings){
        if (building.Type == BUILDING_GRANARY){
             granary_SN = building.SN;
        }
    }
    if (!fruit_flag){
        if (!collect_final){
            ai.DebugText("浆果收集完毕");
            collect_final = 1;
        }
        // 浆果采集结束：手里有货的先送回市镇中心，没货的直接退回空闲池
        for (int i = (int)collectFarmer.size() - 1; i >= 0; i--){
            if (collectFarmer[i].Resource != 0){
                if (collectFarmer[i].ResourceSort == HUMAN_GRANARYFOOD){
                    recycle(collectFarmer[i], granary_SN);
                }else if (collectFarmer[i].ResourceSort == HUMAN_WOOD){
                    recycle(collectFarmer[i], center_SN);
                }
            }else{
                idleFarmer.push_back(collectFarmer[i]);
                collectFarmer.erase(collectFarmer.begin() + i);
            }
        }
        return;
    }
    while ((int)collectFarmer.size() < num && !idleFarmer.empty()){
        collectFarmer.push_back(idleFarmer.back());
        idleFarmer.pop_back();
    }
    while ((int)collectFarmer.size() > num && !collectFarmer.empty()){
        idleFarmer.push_back(collectFarmer.back());
        collectFarmer.pop_back();
    }
    if (collectFarmer.empty()) return;

    // 浆果丛只剩 1丛时（0 丛的情况上面已经 return 了），只留 4 个人采集
    bool few_bush = (bush_cnt <= 1);
    // 已经在采浆果的人：工作对象是浆果丛，且不是空闲状态
    std::set<int> bush_sn;
    for (tagResource& resource : info.resources){
        if (resource.Type == RESOURCE_BUSH && is_restricted(resource)) bush_sn.insert(resource.SN);
    }
    int gatherer_cnt = 0;
    for (tagFarmer& farmer : collectFarmer){
        if (farmer.NowState != HUMAN_STATE_IDLE && bush_sn.count(farmer.WorkObjectSN)){
            gatherer_cnt++;
        }
    }
    int limit = few_bush ? 3 : (int)collectFarmer.size();
    int room = limit - gatherer_cnt;      // 还能再派几个人去采浆果

    for (tagFarmer& farmer : collectFarmer){
        if (farmer.NowState != HUMAN_STATE_IDLE) continue;
        if (room > 0){
            int bush = find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_BUSH, 1, true);
            if (bush != -1){
                ai.HumanAction(farmer.SN, bush);
                room--;
                continue;
            }
        }
        if (!few_bush) continue;
        // 采集名额已满：剩下的人不下岗，留在 collectFarmer 里先去砍树攒资源
        int tree = find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_TREE, 1, true);
        if (tree != -1){
            ai.HumanAction(farmer.SN, tree);
        }
    }
}
void cut_tree(int num){
    if (num < 0){
        return;
    }
    int farmer_num = cutFarmer.size();
    while ((int)cutFarmer.size() < num && !idleFarmer.empty()){
        cutFarmer.push_back(idleFarmer.back());
        idleFarmer.pop_back();
    }
    while ((int)cutFarmer.size() > num && !cutFarmer.empty()){
        idleFarmer.push_back(cutFarmer.back());
        cutFarmer.pop_back();
    }
    if (!cutFarmer.empty()){
        for (tagFarmer& farmer : cutFarmer){
            if (farmer.NowState == HUMAN_STATE_IDLE){
                ai.HumanAction(farmer.SN, find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_TREE, 1));
                break;
            }
        }
    }
}
void dig_stone(int num){
    if (num < 0){
        return;
    }
    int farmer_num = stoneFarmer.size();
    while ((int)stoneFarmer.size() < num && !idleFarmer.empty()){
        stoneFarmer.push_back(idleFarmer.back());
        idleFarmer.pop_back();
    }
    while ((int)stoneFarmer.size() > num && !stoneFarmer.empty()){
        idleFarmer.push_back(stoneFarmer.back());
        stoneFarmer.pop_back();
    }
    if (!stoneFarmer.empty()){
        for (tagFarmer& farmer : stoneFarmer){
            if (farmer.NowState == HUMAN_STATE_IDLE){
                ai.HumanAction(farmer.SN, find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_STONE, 1));
                break;
            }
        }
    }
}
void dig_gold(int num){
    if (num < 0){
        return;
    }
    int farmer_num = goldFarmer.size();
    while ((int)goldFarmer.size() < num && !idleFarmer.empty()){
        goldFarmer.push_back(idleFarmer.back());
        idleFarmer.pop_back();
    }
    while ((int)goldFarmer.size() > num && !goldFarmer.empty()){
        idleFarmer.push_back(goldFarmer.back());
        goldFarmer.pop_back();
    }
    if (!goldFarmer.empty()){
        for (tagFarmer& farmer : goldFarmer){
            if (farmer.NowState == HUMAN_STATE_IDLE){
                ai.HumanAction(farmer.SN, find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_GOLD, 1));
                break;
            }
        }
    }
}
void build(int type, int aim_x, int aim_y, int k, int num, int wood){
    int building_num = count_building2(type);
    if (building_num >= num){
        return;
    }
    int x=0, y=0;
    if (buildFarmer.size() < 1 && !idleFarmer.empty()){
        buildFarmer.push_back(idleFarmer.back());
        idleFarmer.pop_back();
    }
    if (!buildFarmer.empty()){
        for (tagFarmer& farmer : buildFarmer){
            if (farmer.NowState == HUMAN_STATE_IDLE){
                if (find_land(aim_x, aim_y, x, y, k) && info.Wood >= wood){
                    ai.HumanBuild(farmer.SN, type, x, y);
                    break;
                }
                if (!find_land(aim_x, aim_y, x, y, k)){
                    ai.DebugText("没空地");
                }
            }
        }
    }else{
        ai.DebugText("没人造个鬼");
    }
}
// 建造工保底：保证至少留 1 个专职建造工，避免建造工阵亡后 buildFarmer 变空、没人可派
void keep_builder(){
    if (!buildFarmer.empty()) return;
    if (!idleFarmer.empty()){                 // 优先从空闲池补
        buildFarmer.push_back(idleFarmer.back());
        idleFarmer.pop_back();
        return;
    }
    if ((int)goldFarmer.size() >= 2){          // 空闲池没人：从金矿池借 1 个，保留至少 1 个金矿的
        buildFarmer.push_back(goldFarmer.back());
        goldFarmer.pop_back();
    }
}
void farm(int num){
    //农场检测
    int farm_num = count_building(BUILDING_FARM);
    int farmer_num = (int)collectFarmer.size();
    while ((int)collectFarmer.size() < num && !idleFarmer.empty()){
        collectFarmer.push_back(idleFarmer.back());
        idleFarmer.pop_back();
    }
    while ((int)collectFarmer.size() > num && !collectFarmer.empty()){
        idleFarmer.push_back(collectFarmer.back());
        collectFarmer.pop_back();
    }
    if (collectFarmer.empty()) return;
    // 找谷仓，作为造田的参考位置（还没谷仓时用城镇中心兜底，避免坐标为随机值）
    int granary_x = center_x, granary_y = center_y;
    for (tagBuilding& building : info.buildings){
        if (building.Type == BUILDING_GRANARY){
            granary_x = building.BlockDR;
            granary_y = building.BlockUR;
            break;
        }
    }
    std::set<int> busy;          // 本帧已经派过活的农夫，避免一帧给他下两条指令
    std::set<int> assigned_farm; // 本帧已经派了人的农田，避免一块田一帧派两个人

    // 1) 优先干活：把空闲农夫安排到已完工且没人用的农田上
    int assigned = 0;
    for (int i = 0; i < (int)collectFarmer.size() && assigned < farm_num; i++){
        if (collectFarmer[i].NowState != HUMAN_STATE_IDLE) continue;
        for (tagBuilding& building : info.buildings){
            if (building.Type != BUILDING_FARM) continue;
            if (building.Percent < 100) continue;
            if (assigned_farm.count(building.SN)) continue;
            // 现场判定：这块田是否已被某个“有效占用”的农民盯上
            bool occupied = false;
            for (tagHuman& farmer : collectFarmer){
                if (farmer.WorkObjectSN != building.SN) continue;
                // 状态有效 且 距离不算离谱，才算真占用
                if (farmer.NowState != HUMAN_STATE_IDLE){
                    occupied = true;
                }
            }
            if (occupied) continue;
            ai.HumanAction(collectFarmer[i].SN, building.SN);
            assigned_farm.insert(building.SN);
            busy.insert(collectFarmer[i].SN);
            assigned++;
            break;
        }
    }

    // 2) 空检测（参考 build_finish）：农田已经放下去、进度还是 0，并且没有任何人把它当工作对象
    //    —— 这种田通常是放地基的农夫半路被抽走/阵亡留下的，没人管它永远是 0%
    //    派一个没有农作任务的 collectFarmer 去发现并和它绑定，人仍留在 collectFarmer 里
    for (tagBuilding& building : info.buildings){
        if (building.Type != BUILDING_FARM) continue;
        if (building.Percent != 0) continue;                 // 只看进度还完全是 0 的田
        bool occupied = false;
        for (tagFarmer& farmer : info.farmers){              // 全局查一遍，确认真的没人在管这块田
            if (farmer.WorkObjectSN != building.SN) continue;
            if (farmer.NowState != HUMAN_STATE_IDLE){        // 有人在干才算占用
                occupied = true;
                break;
            }
        }
        if (occupied) continue;
        for (int i = 0; i < (int)collectFarmer.size(); i++){
            if (collectFarmer[i].NowState != HUMAN_STATE_IDLE) continue;   // 要空闲的
            if (busy.count(collectFarmer[i].SN)) continue;                 // 本帧已经派过活的不再动
            ai.HumanAction(collectFarmer[i].SN, building.SN);              // 绑定到这块空田
            busy.insert(collectFarmer[i].SN);
            break;
        }
    }

    // 3) 农田不够再补造田(在谷仓附近)；木头不够就让没活干的农夫去砍树攒木头，人仍留在 collectFarmer 里
    if (count_building2(BUILDING_FARM) < farmer_num){
        for (int i = (int)collectFarmer.size() - 1; i >= 0; i--){
            if (collectFarmer[i].NowState != HUMAN_STATE_IDLE) continue;
            if (busy.count(collectFarmer[i].SN)) continue;
            bool wood_enough = ((info.Wood >= BUILD_FARM_WOOD && count_building2(BUILDING_FARM) <= 4) || info.Wood > 140);
            if (wood_enough){
                int farm_x, farm_y;
                if (find_land(granary_x, granary_y, farm_x, farm_y, 3)){
                    ai.HumanBuild(collectFarmer[i].SN, BUILDING_FARM, farm_x, farm_y);
                    break;
                }
            }else{
                // 木头不够：不下岗，先去砍树攒木头，攒够再回来造田
                int tree_sn = find_object(collectFarmer[i].BlockDR, collectFarmer[i].BlockUR, RESOURCE_TREE, 1);
                if (tree_sn != -1){
                    ai.HumanAction(collectFarmer[i].SN, tree_sn);
                    busy.insert(collectFarmer[i].SN);
                }
            }
        }
    }
}
void build_finish(){
    if (!buildFarmer.empty()){
        if (buildFarmer.front().NowState == HUMAN_STATE_IDLE){
            for (tagBuilding& building : info.buildings){
                if (building.Percent < 100 && building.Type != BUILDING_FARM){
                    for (tagFarmer farmer : info.farmers){
                        if (farmer.WorkObjectSN == building.SN){
                            continue;
                        }
                    }
                    ai.HumanAction(buildFarmer.front().SN, building.SN);
                    break;
                }
            }
        }
    }
}
void resource_stock(int r_type, int b_type){
    int flag = 0;
    double d_min;
    int r_x, r_y;
    for (tagResource& resource : info.resources){
        if (resource.Type == r_type){
            r_x = resource.BlockDR, r_y = resource.BlockUR;
            for (tagBuilding& building : info.buildings){
                if (building.Type == b_type){
                    double dd = sqrt((resource.BlockDR - building.BlockDR)*(resource.BlockDR - building.BlockDR) + (resource.BlockUR - building.BlockUR)*(resource.BlockUR - building.BlockUR));
                    if (!flag || dd < d_min){
                        d_min = dd;
                        flag = 1;
                    }
                }
            }
            break;
        }
    }
    if (d_min > 8){
        build(b_type, r_x, r_y, 3, count_building(b_type) + 1, 150);
    }
}

int safe_x, safe_y;
int priest_SN;
// 判断某个格子是否在某座已完工箭塔的保护圈内（radius 单位：格）
bool in_tower_cover(int x, int y, int radius){
    bool has_tower = false;
    for (tagBuilding& building : info.buildings){
        if (building.Type != BUILDING_ARROWTOWER) continue;
        if (building.Percent < 100) continue;      // 与 defend 里箭塔的过滤条件一致
        has_tower = true;
        const int dx = x - building.BlockDR;
        const int dy = y - building.BlockUR;
        if (dx * dx + dy * dy <= radius * radius){
            return true;
        }
    }
    return !has_tower;   // 还没造出箭塔时不禁用治疗
}
// 抓远程单位
static bool is_enemy_ranged(tagArmy enemy){
    switch (enemy.Sort){
    case AT_SLINGER: case AT_BOWMAN: case AT_IMPROVED:
    case AT_COMPOSITE_BOWMAN: case AT_CHARIOT_ARCHER:
    case AT_STONE_THROWER: case AT_SHIP:
        return true;
    default:            // AT_PRIEST 是转化单位，不算远程攻击
        return false;
    }
}

// 是不是近战兵种：挡箭塔伤害、贴脸扛伤只派近战；远程/祭司/投石车不算。
// （和 is_enemy_ranged 一个口径，反过来用）
static bool is_melee_sort(int sort){
    switch (sort){
    case AT_PRIEST:
    case AT_SLINGER: case AT_BOWMAN: case AT_IMPROVED:
    case AT_COMPOSITE_BOWMAN: case AT_CHARIOT_ARCHER:
    case AT_STONE_THROWER: case AT_SHIP:
        return false;
    default:
        return true;
    }
}

// 敌方单位的攻击/转化射程（格）：走位时按"离对方射程还剩多少格"算，而不是只看直线距离，
// 这样被远程打的时候会主动往外挪，退出对方射程
static double enemy_range_blocks(int sort){
    switch (sort){
    case AT_SLINGER:          return double(DIS_SLINGER);
    case AT_BOWMAN:           return double(DIS_BOWMAN);
    case AT_IMPROVED:         return double(DIS_IMPROVEDBOWMAN2);   // 升级弓取较远的那一档
    case AT_COMPOSITE_BOWMAN: return double(DIS_COMPOSITE_BOWMAN);
    case AT_CHARIOT_ARCHER:   return double(DIS_CHARIOT_ARCHER);
    case AT_STONE_THROWER:    return double(DIS_STONE_THROWER);
    case AT_SHIP:             return double(DIS_SHIP);
    case AT_PRIEST:           return double(DIS_PRIEST);            // 敌方祭司也会转化我们
    default:                  return 1.0;                            // 近战：贴脸算 1 格
    }
}
int find_enemy_ = 0;
static bool can_pass(int x, int y){
    int t = (*info.theMap)[x][y].type;
    if (t == MAPPATTERN_OCEAN || t == MAPPATTERN_SHOAL || (t == MAPPATTERN_UNKNOWN && find_enemy_)) return false;            // 海/河：不能走
    if (my_map[x][y] >= 100 && my_map[x][y] < 300) return false;   // 建筑/资源占格
    return true;
}

// ===== 进攻日志 =====
// 关键事件打一条，统一前缀 [进攻]，方便跟农民/经济那些日志区分开。
// 同一个 key 的内容没变就不重复打，另外限速 30 帧，防止状态在阈值上来回抖刷屏。
static const int LOG_RALLY = 1, LOG_GATHER = 2, LOG_READY = 3, LOG_FORM = 4,
                 LOG_FOCUS = 5, LOG_BUILD = 6, LOG_GOAL = 7, LOG_PRIEST_CONVERT = 8,
                 LOG_PRIEST_MODE = 9, LOG_STOCK = 10, LOG_FIGHT = 11,
                 LOG_LOCK = 12, LOG_RETREAT = 13, LOG_PRIEST_HEAL = 14,
                 LOG_YARD_WAIT = 15;
struct AttackLogSlot { int key; QString msg; int frame; };
static void attack_log(int key, const QString& msg){
    static std::vector<AttackLogSlot> seen;
    const int MIN_GAP = 30;                  // 同一个 key 最快 30 帧一条
    for (size_t i = 0; i < seen.size(); i++){
        if (seen[i].key != key) continue;
        if (seen[i].msg == msg) return;      // 内容和上次一样 -> 不刷屏
        seen[i].msg = msg;
        if (info.GameFrame - seen[i].frame < MIN_GAP) return;
        seen[i].frame = info.GameFrame;
        ai.DebugText(QString("[进攻] ") + msg);
        return;
    }
    AttackLogSlot s = { key, msg, info.GameFrame };
    seen.push_back(s);
    ai.DebugText(QString("[进攻] ") + msg);
}
// 低频但每次都想看见的（卡住、超时这类），不做去重
static void attack_log_now(const QString& msg){
    ai.DebugText(QString("[进攻] ") + msg);
}
// 日志里的兵种名：SN 后面挂一个中文名，方便一眼看出打的是谁
static QString soldier_name(int sort){
    switch (sort){
    case AT_CLUBMAN:          return QString("棍兵");
    case AT_SLINGER:          return QString("投石兵");
    case AT_BOWMAN:           return QString("弓兵");
    case AT_SCOUT:            return QString("斥候");
    case AT_SWORDSMAN:        return QString("剑士");
    case AT_IMPROVED:         return QString("升级弓兵");
    case AT_CAVALRY:          return QString("骑兵");
    case AT_SHIP:             return QString("战船");
    case AT_STONE_THROWER:    return QString("投石车");
    case AT_PRIEST:           return QString("祭司");
    case AT_HOPLITE:          return QString("方阵兵");
    case AT_CHARIOT:          return QString("战车");
    case AT_CHARIOT_ARCHER:   return QString("战车弓兵");
    case AT_BROADSWORDSMAN:   return QString("阔剑兵");
    case AT_COMPOSITE_BOWMAN: return QString("复合弓兵");
    default:                  return QString("兵种") + QString::number(sort);
    }
}

// ===== 地图形势：哪些格子能落脚 =====
// 已验证能走/能站的格子：己方单位真正站过的位置。军队优先往这些格子上靠，
// 相当于把"这条路我走过"的经验共享给全队，不用各自去试水、试墙角。
static bool walk_ok[100][100];
static int  walk_ok_frame = -100000;
static void update_walk_ok(){
    if (info.GameFrame - walk_ok_frame < 8) return;    // 每 8 帧记一次就够
    walk_ok_frame = info.GameFrame;
    for (const tagArmy& a : info.armies){
        if (a.Blood <= 0) continue;
        walk_ok[safe(a.BlockDR)][safe(a.BlockUR)] = true;
    }
    for (const tagFarmer& f : info.farmers){
        walk_ok[safe(f.BlockDR)][safe(f.BlockUR)] = true;
    }
}

// 队长实际走过的一串格子（隔几格记一个）。掉队的单位顺着这条路追，
// 大家走的是同一条已验证的路，就能一起到达，而不是各找各的。
static vector<Point> march_trail;
static void trail_push(int x, int y){
    if (!march_trail.empty()){
        const Point& last = march_trail.back();
        if (last.x == x && last.y == y) return;
        if (find_distance(last.x, last.y, x, y) < 3.0) return;   // 记太密没意义
    }
    march_trail.push_back(Point(safe(x), safe(y)));
    if ((int)march_trail.size() > 64) march_trail.erase(march_trail.begin());
}

// 这一格离障碍（建筑 + 资源）够不够远：自己的建筑/资源看 my_map（100~199 建筑、
// 200~299 资源），看得见的敌方建筑按占地格数外扩 margin 格。建筑和资源都是军队卡位
// 的主要来源，落脚点宁可退开两格，也别贴墙角、更别贴着树林/矿脉边。
static bool far_from_obstacle(int x, int y, int margin){
    for (int dx = -margin; dx <= margin; dx++){
        for (int dy = -margin; dy <= margin; dy++){
            int tx = safe(x + dx), ty = safe(y + dy);
            if (my_map[tx][ty] >= 100 && my_map[tx][ty] < 300) return false;   // 建筑/资源
        }
    }
    for (const tagBuilding& b : info.enemy_buildings){
        const int k = building_block_size(b.Type);
        if (k <= 0) continue;
        if (x >= b.BlockDR - margin && x <= b.BlockDR + k - 1 + margin &&
            y >= b.BlockUR - margin && y <= b.BlockUR + k - 1 + margin) return false;
    }
    return true;
}

// 军队能不能站这一格：不是水、不是建筑/资源（can_pass），并且离建筑/资源至少 margin 格
static bool army_can_stand(int x, int y, int margin = 2){
    if (x < 0 || y < 0 || x >= 100 || y >= 100) return false;
    if (!can_pass(x, y)) return false;
    return far_from_obstacle(x, y, margin);
}

// 在 (x, y) 附近找军队能落脚的地方：先找"己方站过、验证能走"的格子，再找地形允许
// 且离建筑 margin 格以上的，最后才退到"只要能站"。返回 false 表示附近确实没地方站。
static bool find_standable(int x, int y, int& out_x, int& out_y, int margin = 2, int max_r = 8){
    const int bx = safe(x), by = safe(y);
    for (int pass = 0; pass < 3; pass++){
        for (int r = 0; r <= max_r; r++){
            for (int dx = -r; dx <= r; dx++){
                for (int dy = -r; dy <= r; dy++){
                    if (abs(dx) != r && abs(dy) != r) continue;
                    int tx = safe(bx + dx), ty = safe(by + dy);
                    if (pass == 0){
                        if (!walk_ok[tx][ty] || !can_pass(tx, ty)) continue;   // 有人站过
                    }else if (pass == 1){
                        if (!army_can_stand(tx, ty, margin)) continue;
                    }else{
                        if (!can_pass(tx, ty)) continue;
                    }
                    out_x = tx; out_y = ty;
                    return true;
                }
            }
        }
    }
    return false;
}

// ===== 进攻队形：等"人差不多齐、位置差不多"再打 =====
// 队形半径（格）：战斗单位大多聚到锚点这么近，才算人齐了。
static const double COHESION_R = 20.0;
static const double COHESION_RATIO = 0.35;      // 至少这么多人靠拢才算齐
static const int REGROUP_WAIT_MS = 4000;      // 收拢最长等这么久（有人卡死时的兜底）
static int regroup_begin_frame = -1;           // 这一轮"没齐"是从哪一帧开始的
static bool regroup_giveup = false;            // 等太久就按现状推进，直到真的聚齐再恢复

// 某个点周围 (2*max_r+1)^2 的候选落脚点（由外向内），排队顺序分三层：
//   ① 己方单位站过、验证能走的格子；② 地形允许且离建筑 margin 格以上；
//   ③ 只要能站（贴建筑也认，兜底）。
// 集结点和行军队形共用：大家都往同一批靠谱的格子上挤，不会各自去撞水/撞墙角。
static vector<Point> positions_around(int cx, int cy, int max_r = 2, int margin = 2){
    vector<Point> best, ok, fallback;
    for (int radius = max_r; radius >= 0; radius--){
        for (int dx = -radius; dx <= radius; dx++){
            for (int dy = -radius; dy <= radius; dy++){
                if (abs(dx) != radius && abs(dy) != radius) continue;
                int x = safe(cx + dx), y = safe(cy + dy);
                if (!can_pass(x, y)) continue;                       // 水/建筑/资源直接不要
                if (!far_from_obstacle(x, y, margin)){
                    fallback.push_back(Point(x, y));
                    continue;
                }
                if (walk_ok[x][y]) best.push_back(Point(x, y));
                else               ok.push_back(Point(x, y));
            }
        }
    }
    vector<Point> positions = best;
    positions.insert(positions.end(), ok.begin(), ok.end());
    positions.insert(positions.end(), fallback.begin(), fallback.end());
    return positions;
}

// 每个单位的队形落点偏移（相对目标中心），一旦确定就不再改：目标中心移动时落点跟着平移。
// 目的是让几十个兵各占一格（不同落点），不要全挤在同一个集结点/推进点上——后期卡住的主因。
static unordered_map<int, Point> unit_offset;

static Point unit_goal(int sn, int ax, int ay){
    if (ax < 0 || ay < 0) return Point(ax, ay);
    auto it = unit_offset.find(sn);
    if (it == unit_offset.end()){
        auto key = [](int x, int y)->long long{ return (long long)x * 1000 + y; };
        unordered_map<long long, int> taken;          // 已被别的单位占掉的绝对格
        for (auto& kv : unit_offset){
            taken[key(ax + kv.second.x, ay + kv.second.y)] = kv.first;
        }
        vector<Point> cand = positions_around(ax, ay);
        Point off(0, 0);
        for (const Point& p : cand){
            if (taken.count(key(p.x, p.y))) continue;
            off = Point(p.x - ax, p.y - ay);
            break;
        }
        unit_offset[sn] = off;
        it = unit_offset.find(sn);
    }
    const int gx = safe(ax + it->second.x);
    const int gy = safe(ay + it->second.y);
    if (!can_pass(gx, gy)) return Point(ax, ay);        // 平移后落到障碍上就退回中心
    return Point(gx, gy);
}

// 有没有己方单位正在被敌人打。已经在挨打就必须还手，不能为了等人齐干挨打。
static bool army_under_attack(){
    for (const tagArmy& enemy : info.enemy_armies){
        for (const tagArmy& own : info.armies){
            if (enemy.WorkObjectSN == own.SN) return true;
        }
    }
    return false;
}

// 队长周围 radius 格内有没有看到敌兵。用来判"敌方来兵了"——看到就立刻后撤骗兵，
// 不等队形齐、也不等挨打。
static bool enemy_approaching(const tagArmy* leader, double radius){
    if (leader == nullptr) return !info.enemy_armies.empty();
    for (const tagArmy& enemy : info.enemy_armies){
        if (enemy.Blood <= 0) continue;
        if (find_distance(leader->BlockDR, leader->BlockUR,
                          enemy.BlockDR, enemy.BlockUR) <= radius) return true;
    }
    return false;
}

// 敌方"兵线 + 建筑"是否已经清空（只看视野内）：
// 没有任何敌军，且除了武器场（要留着给祭司转化）之外没有别的敌建筑。
// 只有清空之后才允许转化武器场——转化=胜利，所以先把场子清干净。
static bool enemy_cleared(){
    for (const tagArmy& e : info.enemy_armies){
        if (e.Blood > 0) return false;          // 还有敌军
    }
    for (const tagBuilding& b : info.enemy_buildings){
        if (b.Type == BUILDING_SIEGE) continue; // 武器场要留着转化，不算
        return false;                           // 还有别的敌建筑
    }
    return true;
}

// 视野里已经没有任何活着的敌兵，只剩敌建筑（箭塔/兵营/武器场…）。
// 这时候该"猛推硬拆"，和兵线还在时的后撤/勾引彻底分开。
static bool only_enemy_buildings_left(){
    for (const tagArmy& e : info.enemy_armies){
        if (e.Blood > 0) return false;          // 还有活着的敌兵
    }
    for (const tagBuilding& b : info.enemy_buildings){
        (void)b;
        return true;                            // 没有敌兵、还有敌建筑
    }
    return false;
}

// 敌方"兵线"是否已经清空：视野里没有活着的敌兵，而且这一波兵线已经确认打完
// （探针摸到武器场一路无兵，或计时判定清空）。转化武器场=胜利，必须等兵线清空
// 之后才转化，免得身上还挂着一波兵就急着冲进去。
// 注意：这里只看兵线，不要求把敌方箭塔都拆掉——塔交给近战兵扛伤，
// 祭司躲在后面安全转化（见 tank_enemy_towers_for_priest / yard_convert_ready）。
static bool wave_cleared(){
    for (const tagArmy& e : info.enemy_armies){
        if (e.Blood > 0) return false;          // 视野里还有敌兵 -> 兵线没清
    }
    return !enemy_line_alive && (probe_line_clear || enemy_wave_cleared);
}

// 这两个用到 enemy_siege_yard，在下面才定义：先声明，供祭司转化处调用。
static bool yard_convert_ready(const tagArmy* priest);
static bool tank_enemy_towers_for_priest(tagArmy* priest);
static int  enemy_siege_yard(int* out_x, int* out_y);
static int  yard_threat_towers(int yard_x, int yard_y,
                               int* out_sn, int* out_x, int* out_y, int cap);

// 视野里"够得着"的敌方武器场 SN（建筑按左上角坐标算，给 +6 格宽限）；没有返回 -1
static int yard_in_reach(const tagArmy* priest){
    if (priest == nullptr) return -1;
    for (const tagBuilding& b : info.enemy_buildings){
        if (b.Type != BUILDING_SIEGE) continue;
        if (find_distance(priest->BlockDR, priest->BlockUR, b.BlockDR, b.BlockUR)
            <= double(DIS_PRIEST) + 6.0) return b.SN;
    }
    return -1;
}

// 队形锚点：默认以队长为矛头；队长一个人冲到前面去了，就改用大部队重心的位置，
// 连队长一起拉回来等大部队。返回 false 表示没有可用的锚点。
static bool formation_anchor(const tagArmy* leader, int& ax, int& ay){
    long long sx = 0, sy = 0;
    int n = 0;
    for (const tagArmy& army : info.armies){
        if (army.Blood <= 0 || army.Sort == AT_PRIEST) continue;
        if (leader != nullptr && army.SN == leader->SN) continue;   // 重心不含队长
        sx += army.BlockDR; sy += army.BlockUR; n++;
    }
    if (n <= 0){
        if (leader == nullptr) return false;
        ax = leader->BlockDR; ay = leader->BlockUR;
    }else{
        const int mx = safe(int(sx / n + 0.5));
        const int my = safe(int(sy / n + 0.5));
        if (leader != nullptr &&
            find_distance(leader->BlockDR, leader->BlockUR, mx, my) <= COHESION_R){
            ax = leader->BlockDR; ay = leader->BlockUR;      // 队长和大部队在一起 -> 他带头
        }else{
            ax = mx; ay = my;                                // 队长冲太前/掉队 -> 先等大部队
        }
    }
    if (!can_pass(ax, ay)){          // 锚点落在障碍上：就近挪一格能站人的地方
        bool found = false;
        for (int r = 1; r <= 6 && !found; r++){
            for (int ox = -r; ox <= r && !found; ox++){
                for (int oy = -r; oy <= r; oy++){
                    if (abs(ox) != r && abs(oy) != r) continue;
                    int tx = safe(ax + ox), ty = safe(ay + oy);
                    if (can_pass(tx, ty)){ ax = tx; ay = ty; found = true; break; }
                }
            }
        }
        if (!found) return false;
    }
    return true;
}

// 人差不多齐了没：战斗单位（祭司单独管、投石车腿短吊队尾，都不算）里
// 至少有 COHESION_RATIO 的比例聚在锚点 COHESION_R 之内；队长自己跑远了也不算齐。
static bool army_gathered(const tagArmy* leader, int& ax, int& ay){
    if (!formation_anchor(leader, ax, ay)) return true;
    if (leader != nullptr &&
        find_distance(leader->BlockDR, leader->BlockUR, ax, ay) > COHESION_R){
        return false;       // 锚点已经换成大部队重心 -> 队长先归队
    }
    int alive_cnt = 0, near_cnt = 0;      // 注意：不要用 near/far 当变量名，Windows 头文件里是宏
    for (const tagArmy& army : info.armies){
        if (army.Blood <= 0 || army.Sort == AT_PRIEST) continue;
        if (army.Sort == AT_STONE_THROWER) continue;
        alive_cnt++;
        if (find_distance(army.BlockDR, army.BlockUR, ax, ay) <= COHESION_R) near_cnt++;
    }
    if (alive_cnt <= 0) return true;
    int required = int(alive_cnt * COHESION_RATIO + 0.5);
    if (required < 1) required = 1;
    return near_cnt >= required;
}

// 大部队是不是攒在重心附近——只看参战兵，**不看队长跑没跑远**。
// "集结区前进"用这个：队长被选成突击者出去探路时，不能因此把推进卡住。
static bool army_massed(){
    long long sx = 0, sy = 0;
    int n = 0;
    for (const tagArmy& army : info.armies){
        if (army.Blood <= 0 || army.Sort == AT_PRIEST) continue;
        if (army.Sort == AT_STONE_THROWER) continue;
        sx += army.BlockDR; sy += army.BlockUR; n++;
    }
    if (n <= 0) return true;
    const int mx = safe(int(sx / n + 0.5));
    const int my = safe(int(sy / n + 0.5));
    int near_cnt = 0;
    for (const tagArmy& army : info.armies){
        if (army.Blood <= 0 || army.Sort == AT_PRIEST) continue;
        if (army.Sort == AT_STONE_THROWER) continue;
        if (find_distance(army.BlockDR, army.BlockUR, mx, my) <= COHESION_R) near_cnt++;
    }
    int required = int(n * COHESION_RATIO + 0.5);
    if (required < 1) required = 1;
    return near_cnt >= required;
}

// ===== 行军：每个兵自己朝固定目标一步步走 =====
// 目标 (ax, ay) 是固定的集结点/锚点：卡住只改"这一步往哪个方向绕"，绝不改目标。
// 到位阈值 1 格；卡住判定 = blockDR/blockUR 连续 MOVE_STUCK_LIMIT 帧没变。
static const double ARRIVE_R = 1.0;          // 到位阈值：离目标 1 格以内就不再下命令
static const int    STEP_MAX = 16;            // 一次朝目标最多迈几格
static const int    MOVE_INTERVAL = 20;      // 同一单位最快每 20 帧重下一次命令
static const int    MOVE_STUCK_LIMIT = 40;   // blockDR/blockUR 连续这么多帧没变 = 卡住
static const double TURN_DEG[5] = { 0.0, 45.0, -45.0, 90.0, -90.0 };   // 卡住后的绕行档

struct MoveStay {
    int bx = -100000, by = -100000;   // 上一次 Block 坐标
    int stay = 0;                     // 连续没变的帧数
    int turn = 0;                     // 绕行档（0=直走，1..4=左右绕）
    int last_cmd = -100000;           // 上一次下命令的帧
    int last_tx = -1, last_ty = -1;   // 上一次下发的落脚格（用来判断"目标没变就别重下"）
};
static unordered_map<int, MoveStay> move_stay;

// 让一个军队单位朝 (ax, ay) 走一步（下发的是"中间路点"，不是终点）。返回是否下了命令。
// retask_moving=false：只招呼"空闲的"和"卡住的"，正在正常走路的不打断；
//                true：连正在走的也重新指一次（后撤骗兵那种要强行拉回来的场合）。
static bool moveArmy(tagArmy& army, int ax, int ay, bool retask_moving){
    if (army.Blood <= 0) return false;
    if (find_distance(army.BlockDR, army.BlockUR, ax, ay) <= ARRIVE_R) return false;   // 到了
    MoveStay& st = move_stay[army.SN];

    // —— 卡住检测：只看 blockDR/blockUR 在 MOVE_STUCK_LIMIT 帧内有没有变 ——
    if (army.BlockDR == st.bx && army.BlockUR == st.by){
        st.stay++;
    }else{
        st.stay = 0; st.turn = 0;                     // 挪窝了就回正
        st.bx = army.BlockDR; st.by = army.BlockUR;
    }
    bool stuck = false;
    if (st.stay >= MOVE_STUCK_LIMIT){
        st.turn++;
        if (st.turn > 4) st.turn = 0;                 // 绕完一圈回正
        st.stay = 0;
        stuck = true;
        ai.DebugText(QString("[进攻] 卡住绕行: SN=") + QString::number(army.SN) +
                     "（" + soldier_name(army.Sort) + "） 卡在 " +
                     QString::number(army.BlockDR) + "," + QString::number(army.BlockUR) +
                     " 目标 " + QString::number(ax) + "," + QString::number(ay) +
                     " 绕行档 " + QString::number(st.turn));
    }

    // —— 方向：目标方向按绕行档偏转 ——
    double dx = double(ax - army.BlockDR), dy = double(ay - army.BlockUR);
    const double len = sqrt(dx * dx + dy * dy);
    if (len < 0.001) return false;
    dx /= len; dy /= len;
    const double a = TURN_DEG[st.turn] * 3.14159265358979 / 180.0;
    const double nx = dx * cos(a) - dy * sin(a);
    const double ny = dx * sin(a) + dy * cos(a);

    // —— 这一步的落点：从大到小试步长，落点必须"能站"（水/建筑/资源都不行）——
    // 先按"离建筑/资源 ≥2 格"挑；挑不到就放宽到"这一格本身不是障碍"，
    // 保证永远不会踩到水/建筑/树上，又不会在资源密集处完全走不动。
    int step = int((len < double(STEP_MAX)) ? len : double(STEP_MAX));
    if (step < 1) step = 1;
    const int margin_try[2] = { 2, 0 };
    int tx = -1, ty = -1;
    for (int m = 0; m < 2 && tx < 0; m++){
        for (int s = step; s >= 1; s--){
            const int cx = safe(army.BlockDR + int(nx * s + (nx >= 0 ? 0.5 : -0.5)));
            const int cy = safe(army.BlockUR + int(ny * s + (ny >= 0 ? 0.5 : -0.5)));
            if (cx == army.BlockDR && cy == army.BlockUR) continue;    // 没挪窝
            if (!army_can_stand(cx, cy, margin_try[m])) continue;      // 落点不合法
            tx = cx; ty = cy;
            break;
        }
    }
    if (tx < 0) return false;                     // 这一步没处落，交给下一帧 / 绕行档

    // —— 指令量控制（别把引擎的指令队列刷爆）——
    if (st.last_cmd == info.GameFrame) return false;              // 同一单位一帧最多一条
    const bool idle = (army.NowState == HUMAN_STATE_IDLE);
    if (!idle && !stuck && !retask_moving) return false;          // 正在正常走 -> 不打扰
    const bool same_target = (tx == st.last_tx && ty == st.last_ty);
    if (same_target && !idle && !stuck) return false;             // 正在执行同一条 -> 不重下
    if (!stuck && info.GameFrame - st.last_cmd < MOVE_INTERVAL) return false;   // 节流

    ai.HumanMove(army.SN, (tx + 0.5) * BLOCKSIDELENGTH, (ty + 0.5) * BLOCKSIDELENGTH);
    st.last_cmd = info.GameFrame;
    st.last_tx = tx; st.last_ty = ty;
    return true;
}

// 把人收拢到锚点周围：掉队的往前靠，冲太前的（含队长）也往回靠。
// 开环：每个兵朝锚点 (ax, ay) 只下一条命令（open_loop_move_to），锚点固定不变。
// chase_runaways=true：连"正在往远处跑"的也拦回来（没接战时等人用）；
// false：只招呼站着不动的，正在冲锋/撤退的不打断（打起来以后收拢用）。
static void hold_formation(int ax, int ay, bool chase_runaways){
    if (ax < 0 || ay < 0) return;
    for (tagArmy& army : info.armies){
        if (army.Blood <= 0 || army.Sort == AT_PRIEST) continue;
        // 已经在队形范围内的人不再下指令（省指令量：战场上几十号人不该每帧都被重指）
        if (find_distance(army.BlockDR, army.BlockUR, ax, ay) <= COHESION_R) continue;
        if (army.NowState == HUMAN_STATE_IDLE || chase_runaways){
            open_loop_move_to(army, ax, ay, false);   // 开环：一条命令，之后不再逐帧微操
        }
    }
}

// 没成功集结却已经挨打时的"骗兵"后撤：朝我方市镇中心方向退（有集结点就退到集结点
// 那条线）。这里只负责算落点；真正的后撤由 attack() 的状态机开环下发一条命令（要求 2）。
static bool choose_retreat_point(int ax, int ay, int& rx, int& ry){
    rx = -1; ry = -1;
    if (rally_x >= 0 && rally_y >= 0){
        rx = rally_x;                       // 退到"敌营往我方退 RALLY_BACKOFF 格"那条线
        ry = rally_y;
    }else if (ax >= 0 && ay >= 0){
        const double dx = double(center_x - ax);
        const double dy = double(center_y - ay);
        const double len = sqrt(dx * dx + dy * dy);
        if (len > 0.001){
            rx = safe(ax + int(dx / len * RETREAT_STEP + (dx >= 0 ? 0.5 : -0.5)));
            ry = safe(ay + int(dy / len * RETREAT_STEP + (dy >= 0 ? 0.5 : -0.5)));
        }
    }
    if (rx < 0 || ry < 0) return false;
    int sx, sy;
    if (find_standable(rx, ry, sx, sy, 2, 6)){
        rx = sx; ry = sy;
    }
    return true;
}

// 大部队跟着队长：落在队长附近的补到队长周围的空位；掉队太远的先顺着
// "队长走过的路"（已验证能走的格子）往前追，全队走同一条路，不会各自乱撞。
static void follow_leader(const tagArmy* leader){
    if (leader == nullptr || leader->Blood <= 0) return;
    // 队长的路迹是否还新鲜：太老（说明中间打了仗/绕了别的路）就别拿来当向导
    const bool trail_fresh = !march_trail.empty() &&
        find_distance(march_trail.back().x, march_trail.back().y,
                      leader->BlockDR, leader->BlockUR) <= 40.0;
    for (tagArmy& army : info.armies){
        if (army.Blood <= 0 || army.Sort == AT_PRIEST) continue;
        if (army.SN == leader->SN) continue;
        if (army.NowState != HUMAN_STATE_IDLE) continue;
        const double d = find_distance(army.BlockDR, army.BlockUR,
                                       leader->BlockDR, leader->BlockUR);
        if (d <= COHESION_R * 0.6) continue;
        if (trail_fresh && d > COHESION_R * 1.5){
            // 先找到自己离路迹最近的那一节，再顺着路往队长方向推进约 12 格
            int near_i = -1;
            double near_d = 1e18;
            for (int i = 0; i < (int)march_trail.size(); i++){
                double td = find_distance(army.BlockDR, army.BlockUR,
                                          march_trail[i].x, march_trail[i].y);
                if (td < near_d){ near_d = td; near_i = i; }
            }
            if (near_i >= 0){
                int ahead = near_i;
                for (int i = near_i + 1; i < (int)march_trail.size(); i++){
                    if (find_distance(march_trail[near_i].x, march_trail[near_i].y,
                                      march_trail[i].x, march_trail[i].y) > 12.0) break;
                    ahead = i;
                }
                const Point& wp = march_trail[ahead];
                if (find_distance(army.BlockDR, army.BlockUR, wp.x, wp.y) > 2.5){
                    ai.HumanMove(army.SN, (wp.x + 0.5) * BLOCKSIDELENGTH,
                                 (wp.y + 0.5) * BLOCKSIDELENGTH);
                }
                continue;
            }
        }
        // 没跟丢太远：朝队长位置自己一步步走过去（目标=队长，不会因为谁卡住而改）
        moveArmy(army, leader->BlockDR, leader->BlockUR, false);
    }
}

// 队长带头往前挪一小步（绝不一个人冲）。每 12 帧最多挪一次；
// 原地卡住超过 STAY_LIMIT 帧就重发一次命令。
static void march_step(tagArmy* leader, int goal_x, int goal_y){
    if (leader == nullptr || leader->Blood <= 0) return;
    static int last_step_frame = -100000;
    static int last_bx = -1, last_by = -1, stay_cnt = 0;
    const int STAY_LIMIT = 40;
    if (leader->BlockDR == last_bx && leader->BlockUR == last_by){
        stay_cnt++;
    }else{
        stay_cnt = 0;
        last_bx = leader->BlockDR; last_by = leader->BlockUR;
    }
    const bool stuck = (stay_cnt >= STAY_LIMIT);
    if (!stuck){
        if (leader->NowState != HUMAN_STATE_IDLE) return;
        if (info.GameFrame - last_step_frame < 12) return;
    }
    if (stuck) attack_log_now("队长推进卡住，重发推进命令");

    const double dx = double(goal_x - leader->BlockDR);
    const double dy = double(goal_y - leader->BlockUR);
    const double len = sqrt(dx * dx + dy * dy);
    if (len < 0.001) return;
    const int step = 5;
    int tx = safe(leader->BlockDR + int(dx / len * step + (dx >= 0 ? 0.5 : -0.5)));
    int ty = safe(leader->BlockUR + int(dy / len * step + (dy >= 0 ? 0.5 : -0.5)));
    if (find_distance(leader->BlockDR, leader->BlockUR, tx, ty) < 1.0) return;
    // 落脚点也按地图形势修一下：别把队长指进水里/资源上/贴着建筑。
    // 修完如果反而离目标更远（被逼着往回走），就保持原样交给引擎绕路，免得来回横跳。
    int sx, sy;
    if (find_standable(tx, ty, sx, sy, 2, 4) &&
        find_distance(sx, sy, goal_x, goal_y) <=
        find_distance(leader->BlockDR, leader->BlockUR, goal_x, goal_y) + 2.0){
        tx = sx; ty = sy;
        if (find_distance(leader->BlockDR, leader->BlockUR, tx, ty) < 1.0) return;
    }
    ai.HumanMove(leader->SN, (tx) * BLOCKSIDELENGTH,
                 (ty) * BLOCKSIDELENGTH);
    last_step_frame = info.GameFrame;
    stay_cnt = 0;
}

// 记录最近一次真正有价值的敌情。被敌人攻击的单位优先，其次取离主营最近的可见敌军。
// 这个坐标既用于集结点，也用于突击者的拉扯方向。
static void record_enemy_contact(){
    int best_x = -1, best_y = -1;
    double best_score = 1e18;
    for (const tagArmy& enemy : info.enemy_armies){
        bool attacking_us = false;
        for (const tagArmy& own : info.armies){
            if (enemy.WorkObjectSN == own.SN){
                attacking_us = true;
                break;
            }
        }
        double score = find_distance(center_x, center_y, enemy.BlockDR, enemy.BlockUR);
        if (attacking_us) score -= 1000.0;
        if (best_x < 0 || score < best_score){
            best_x = enemy.BlockDR;
            best_y = enemy.BlockUR;
            best_score = score;
        }
    }
    if (best_x < 0){
        for (const tagBuilding& enemy : info.enemy_buildings){
            double score = find_distance(center_x, center_y, enemy.BlockDR, enemy.BlockUR);
            if (best_x < 0 || score < best_score){
                best_x = enemy.BlockDR;
                best_y = enemy.BlockUR;
                best_score = score;
            }
        }
    }
    if (best_x >= 0){
        last_enemy_contact_x = best_x;
        last_enemy_contact_y = best_y;
        last_enemy_contact_frame = info.GameFrame;
    }
}

static bool choose_rally_point(){
    // 基准点：① 最终 aim（看到敌方武器场后就是武器场）优先——集结点必须跟着最终目标；
    //        ② 没有 aim 时才取"看得见的敌方建筑里离我方市镇中心最近的那座"；
    //        ③ 连敌建筑都没有（只碰到野战部队）才退回最近一次敌情的位置。
    int enemy_x = -1, enemy_y = -1;
    if (scout_dd_x >= 0){
        enemy_x = scout_dd_x;
        enemy_y = scout_dd_y;
    }else{
        double best_camp = -1;
        for (const tagBuilding& b : info.enemy_buildings){
            double d = find_distance(center_x, center_y, b.BlockDR, b.BlockUR);
            if (best_camp < 0 || d < best_camp){
                best_camp = d;
                enemy_x = b.BlockDR;
                enemy_y = b.BlockUR;
            }
        }
        if (enemy_x < 0){
            enemy_x = last_enemy_contact_x;
            enemy_y = last_enemy_contact_y;
        }
    }
    if (enemy_x < 0 || enemy_y < 0) return false;

    // 第一次探路发现的敌情就是本轮进攻目标，后续不因视野刷新而改掉集结方向。
    rally_target_x = enemy_x;
    rally_target_y = enemy_y;

    double dx = double(center_x - enemy_x);
    double dy = double(center_y - enemy_y);
    double len = sqrt(dx * dx + dy * dy);
    if (len < 0.001){
        enemy_x = safe(MAP_L - 1 - center_x);
        enemy_y = safe(MAP_U - 1 - center_y);
        dx = double(center_x - enemy_x);
        dy = double(center_y - enemy_y);
        len = sqrt(dx * dx + dy * dy);
    }
    if (len < 0.001) return false;

    // 还没开打 -> 先站"待命线"（进攻线再往我方退 RALLY_STAGE_EXTRA 格，更安全）；
    // 一旦开打（assault_started）-> 集结点切回正常进攻线 RALLY_BACKOFF。
    const int backoff = RALLY_BACKOFF + (assault_started ? 0 : RALLY_STAGE_EXTRA);
    int nx = safe(enemy_x + int(dx / len * backoff + (dx >= 0 ? 0.5 : -0.5)));
    int ny = safe(enemy_y + int(dy / len * backoff + (dy >= 0 ? 0.5 : -0.5)));
    // 集结点是全军要站的地方：只要求"这格本身能站"（2×2，不是水/建筑/资源），
    // 不再查 5×5——5×5 的宽松度留给后面给每个兵分落点（positions_around）用。
    int rx, ry;
    if (!find_standable(nx, ny, rx, ry, 0, 6)) return false;   // 找不到落脚点就先不算，下次再试
    rally_x = rx;
    rally_y = ry;
    attack_log(LOG_RALLY, "集结点确定: " + QString::number(rally_x) + "," + QString::number(rally_y) +
               (assault_started ? "（进攻线：敌营往我方市镇中心退 "
                                : "（待命线：敌营往我方市镇中心退 ") +
               QString::number(backoff) + " 格）");
    return true;
}

// 清掉一条兵线之后，把集结点朝敌营方向挪一小步——集结点只前进、不重选，
// 压到敌营脚下（RALLY_STOP_DIST）就停，接下来直接打营。
static void advance_rally_point(){
    if (rally_x < 0 || rally_y < 0) return;
    if (rally_target_x < 0 || rally_target_y < 0) return;
    const double cur_d = find_distance(rally_x, rally_y, rally_target_x, rally_target_y);
    if (cur_d <= RALLY_STOP_DIST){
        attack_log(LOG_RALLY, "集结点已压到敌营脚下，不再前移");
        return;
    }
    // 在周边找"更靠近敌营、又能站人"的那一格。
    // 半径从 RALLY_ADVANCE_STEP 一圈圈往外扩到 RALLY_SEARCH_R，每圈取"离目标最近"的那格；
    // 落点只查 2×2（can_pass：不是水/建筑/资源），不查 5×5；某个半径先找到就停（尽量小步）。
    int best_x = -1, best_y = -1;
    for (int r = RALLY_ADVANCE_STEP; r <= RALLY_SEARCH_R && best_x < 0; r++){
        double ring_best = cur_d;
        int rx = -1, ry = -1;
        for (int dx = -r; dx <= r; dx++){
            for (int dy = -r; dy <= r; dy++){
                if (abs(dx) != r && abs(dy) != r) continue;      // 只取这一圈
                const int tx = safe(rally_x + dx), ty = safe(rally_y + dy);
                if (!can_pass(tx, ty)) continue;                 // 2×2：这格本身能站就行
                const double d = find_distance(tx, ty, rally_target_x, rally_target_y);
                if (d < ring_best - 0.1){ ring_best = d; rx = tx; ry = ty; }
            }
        }
        if (rx >= 0){ best_x = rx; best_y = ry; }
    }
    if (best_x < 0){
        attack_log(LOG_RALLY, "集结点正前方走不通，暂时停在这条线");
        return;
    }
    rally_x = best_x;
    rally_y = best_y;
    attack_log(LOG_RALLY, "兵线清空，集结点前移: " + QString::number(rally_x) + "," +
               QString::number(rally_y));
}

// 在集结点周围使用 5*5 区域。中心拥堵时，引擎会判目标不可达，外围格子可以持续补位。
static vector<Point> rally_positions(){
    if (rally_x < 0 || rally_y < 0) return vector<Point>();
    return positions_around(rally_x, rally_y);
}

// 进攻前的集结状态机。返回 true 才允许后续 attack() 推进和接战。
// 集结落点固定：每个兵都朝"自己的落点"走，绝不因为某个兵卡住就换集结点/换落点。
//   · 部队：一条 HumanMove 直达（交给引擎寻路），卡住靠 reorder 每 40 帧重发同一条；
//   · 祭司：同样是"一条 HumanMove 到落点"，但每帧先过一遍它原有的危险规避
//     （priest_survive_step：被瞄 / 敌人贴到 8 格内 / 正在掉血 -> 先撤），
//     危险没解除时这一帧不下朝集结点的命令。
// 实在解不开由 attack() 的 RALLY_WAIT_MS 兜底放弃。
// 落点来自 rally_positions()，水/建筑/资源都筛过了。

// 祭司的危险规避（实现在后面）：先声明，集结阶段也要用它。
static bool priest_survive_step(tagArmy* priest);

// ===== 卡住诊断（全军扫描）=====
// moveArmy 自己负责"卡住就绕行"；这里只是把"谁卡住了"打一条 DebugText 出来，方便定位
// （不管这一帧是集结、跟队、推进还是防守在驱动军队）。用单独的计数表，不和 moveArmy 抢。
struct StuckScan {
    int bx = -100000, by = -100000;   // 上一次 Block 坐标
    int stay = 0;                     // 连续没变的帧数
};
static unordered_map<int, StuckScan> stuck_scan;
static void scan_stuck_armies(){
    for (tagArmy& army : info.armies){
        if (army.Blood <= 0) continue;
        StuckScan& st = stuck_scan[army.SN];
        if (army.BlockDR == st.bx && army.BlockUR == st.by){
            st.stay++;
        }else{
            st.stay = 0;
            st.bx = army.BlockDR; st.by = army.BlockUR;
        }
        if (st.stay == MOVE_STUCK_LIMIT){      // 刚卡够那一帧报一次，不刷屏
            ai.DebugText(QString("[进攻] 卡住: SN=") + QString::number(army.SN) +
                         "（" + soldier_name(army.Sort) + "） 卡在 " +
                         QString::number(army.BlockDR) + "," + QString::number(army.BlockUR) +
                         " 状态=" + QString::number(army.NowState) +
                         " 细节 " + QString::number(army.DR, 'f', 1) + "," +
                         QString::number(army.UR, 'f', 1) +
                         " 目的坐标 " + QString::number(army.DR0, 'f', 1) + "," +
                         QString::number(army.UR0, 'f', 1) +
                         " 兵力=" + QString::number(army.Blood) + "/" + QString::number(army.MaxBlood));
        }
    }
}

// 到位判定：参战兵（不含祭司/投石车）里，至少 GATHER_RATIO 的比例聚在 (x,y) 半径 COHESION_R 内。
// require_idle=true 时还要求这些兵已经站定（HUMAN_STATE_IDLE），用于"开环走完等 idle"。
static bool army_in_position(int x, int y, bool require_idle, double radius){
    if (x < 0 || y < 0) return true;                 // 没有目标就算到位
    if (radius < 0) radius = COHESION_R;             // 默认用队形半径
    int total = 0, ready = 0;
    for (const tagArmy& army : info.armies){
        if (army.Blood <= 0 || army.Sort == AT_PRIEST) continue;
        if (army.Sort == AT_STONE_THROWER) continue; // 投石车不算在集结/队形里
        total++;
        if (find_distance(army.BlockDR, army.BlockUR, x, y) > radius) continue;
        if (require_idle && army.NowState != HUMAN_STATE_IDLE) continue;
        ready++;
    }
    if (total <= 0) return true;
    int required = int(total * GATHER_RATIO + 0.5);
    if (required < 1) required = 1;
    return ready >= required;
}

// 就近可见敌人：在视野内（info.enemy_armies）挑离基准点最近的一个，顺便带回它的坐标。
static int nearest_visible_enemy(const tagArmy* leader, int& ex, int& ey){
    const int from_x = leader ? leader->BlockDR : center_x;
    const int from_y = leader ? leader->BlockUR : center_y;
    int best_sn = -1;
    double best = 1e18;
    for (const tagArmy& enemy : info.enemy_armies){
        if (enemy.Blood <= 0) continue;
        double d = find_distance(from_x, from_y, enemy.BlockDR, enemy.BlockUR);
        if (best_sn < 0 || d < best){
            best_sn = enemy.SN; best = d;
            ex = enemy.BlockDR; ey = enemy.BlockUR;
        }
    }
    return best_sn;
}

// 投石车后压（要求 4，独立可复用）：让所有投石车一直待在队伍最后方 SIEGE_REAR_DIST 格，
// 但把距离控制在投石车射程（DIS_STONE_THROWER）以内，保证还够得着敌人。
// 只负责站位；开火仍旧交给 focus_enemy_siege / pinpoint_enemy_siege。
static void siege_keep_rear(const tagArmy* leader, int anchor_x, int anchor_y){
    const int ax = (leader != nullptr && leader->Blood > 0) ? leader->BlockDR : anchor_x;
    const int ay = (leader != nullptr && leader->Blood > 0) ? leader->BlockUR : anchor_y;
    if (ax < 0 || ay < 0) return;

    // 敌方方向：优先本轮锁定目标，其次最近敌情，最后退回到地图对面。
    int ex = -1, ey = -1;
    if (scout_dd_x >= 0){ ex = scout_dd_x; ey = scout_dd_y; }
    else if (rally_target_x >= 0){ ex = rally_target_x; ey = rally_target_y; }
    else if (last_enemy_contact_x >= 0){ ex = last_enemy_contact_x; ey = last_enemy_contact_y; }

    double bx, by;
    if (ex >= 0){ bx = double(ax - ex); by = double(ay - ey); }        // 背离敌人 = 队伍后方
    else { bx = double(ax - (MAP_L - 1 - center_x)); by = double(ay - (MAP_U - 1 - center_y)); }
    double len = sqrt(bx * bx + by * by);
    if (len < 0.001){ bx = 1.0; by = 0.0; len = 1.0; }
    bx /= len; by /= len;

    double rear = double(SIEGE_REAR_DIST);
    if (ex >= 0){
        // 射程约束：后压点离敌人不能超出投石车射程（不足就贴近锚点，绝不往敌前顶）。
        const double range = double(DIS_STONE_THROWER) - 2.0;
        const double da = find_distance(ax, ay, ex, ey);
        if (da + rear > range) rear = range - da;
        if (rear < 0) rear = 0;
    }
    const int rx = safe(ax + int(bx * rear + (bx >= 0 ? 0.5 : -0.5)));
    const int ry = safe(ay + int(by * rear + (by >= 0 ? 0.5 : -0.5)));

    int sx = rx, sy = ry;
    if (!find_standable(rx, ry, sx, sy, 2, 6) && !can_pass(rx, ry)) return;

    for (tagArmy& army : info.armies){
        if (army.Sort != AT_STONE_THROWER || army.Blood <= 0) continue;
        if (army.NowState != HUMAN_STATE_IDLE) continue;      // 正在开火/走路就不打扰
        if (find_distance(army.BlockDR, army.BlockUR, sx, sy) <= 2.5) continue;
        open_loop_move_to(army, sx, sy, false);
    }
}

// 集结（开环版，要求 1）：复用 choose_rally_point 算集结点，全队朝"同一个集结点"各下一条
// 开环移动命令，之后每帧只统计"到没到集结点半径内"，到位比例够了就返回 true；卡住先不管。
// 祭司保留危险规避；投石车交给 siege_keep_rear 压后，不参与集结计数。
//
// ===== 集结改用粗步长 A*（本轮新增）=====
//   * 起点 = 这个兵自己的块坐标 (BlockDR, BlockUR)；
//   * 终点 = 集结点分给它的落点（unit_goal，就在集结点 5*5 范围里）；
//   * A* 只在块坐标上搜，邻居 = 8 个方向 × 步长 6~12 格，落点必须 army_can_stand
//     （水/建筑/资源/贴太近都不行），穿障碍的粗步额外加代价；
//   * 路点逐条下达：走到一个再下一条，细节坐标 = 块坐标 * BLOCKSIDELENGTH（不加 0.5）；
//   * 粗路径找不到（或反复卡住重规划还是不行）就退回原来的 open_loop_move_to 直连长命令。
static const int    ASTAR_STEP_MIN   = 6;      // 粗步长下限（格）
static const int    ASTAR_STEP_MAX   = 12;     // 粗步长上限（格）
static const int    ASTAR_STEP_TIER  = 3;      // 步长档位：6 / 9 / 12
static const int    ASTAR_MAX_EXPAND = 1500;   // 最多扩展这么多个结点，超了就当找不到
static const double ASTAR_H_WEIGHT   = 1.3;    // 加权启发：1.0=标准 A*，大一点搜得更快（次优但够用）
static const double ASTAR_ARRIVE_R   = 2.5;    // 离路点这么近（格）就算走到
static const int    ASTAR_STUCK_LIMIT = 60;    // 原地不动这么多帧算卡住
static const int    ASTAR_REPLAN_GAP  = 20;    // 同一兵两次规划最少的帧间隔

struct GatherPath {
    int goal_x = -1, goal_y = -1;                  // 这一轮规划的终点
    std::vector<Point> wp;                         // 路点（不含起点，最后一个是终点）
    int  idx = 0;                                  // 下一个要走的路点
    int  ordered_x = -100000, ordered_y = -100000; // 已经下达的路点
    int  last_bx = -100000, last_by = -100000;     // 上次记录的块坐标（卡住检测）
    int  stay = 0;                                 // 原地不动的帧数
    int  resend = 0;                               // 卡住重发次数
    int  last_cmd_frame = -100000;                 // 上次下命令的帧
    int  plan_frame = -100000;                     // 上次规划的帧
    bool no_path = false;                          // 粗路径失败：退回直连
};
static std::unordered_map<int, GatherPath> gather_path;

// 一段粗线段上能走的格占多少比例（水/建筑/资源算不能走）。
// 用来给"落点合法、但整条线横穿水面/树林"的粗步加罚，避免直接撞进去。
static double seg_pass_ratio(int x0, int y0, int x1, int y1){
    const double d = find_distance(x0, y0, x1, y1);
    if (d < 0.001) return 1.0;
    const int n = int(d * 0.5) + 1;                 // 每 ~2 格采一个点
    int ok = 0;
    for (int i = 0; i <= n; i++){
        const double t = double(i) / double(n);
        const int x = safe(int(x0 + (x1 - x0) * t + 0.5));
        const int y = safe(int(y0 + (y1 - y0) * t + 0.5));
        if (can_pass(x, y)) ok++;
    }
    return double(ok) / double(n + 1);
}

// 粗格 A*：起点/终点都是块坐标，邻居 = 8 方向 × 步长 6~12 格。
// 代价 = 实际距离 ×（1 + 3 × 穿障碍比例）；启发 = 欧氏距离（可采纳且一致）。
static bool astar_plan_path(int sx, int sy, int gx, int gy, std::vector<Point>& out){
    out.clear();
    sx = safe(sx); sy = safe(sy);
    gx = safe(gx); gy = safe(gy);

    // 终点本身不合法（水上/资源上/贴建筑太近）：先就近挪一格能站的地方
    if (!army_can_stand(gx, gy, 1)){
        int ax, ay;
        if (!find_standable(gx, gy, ax, ay, 1, 4)) return false;
        gx = ax; gy = ay;
    }
    if (sx == gx && sy == gy) return true;

    // 静态表 + stamp：O(1) 清零，不用每次抹 100*100
    static int    stamp[100][100];
    static double gbest[100][100];
    static int    parent[100][100];
    static int    stamp_id = 0;
    stamp_id++;
    if (stamp_id <= 0){ memset(stamp, 0, sizeof(stamp)); stamp_id = 1; }

    struct Cmp {
        bool operator()(const std::pair<double, long long>& a,
                        const std::pair<double, long long>& b) const{
            return a.first > b.first;               // 小顶堆
        }
    };
    std::priority_queue<std::pair<double, long long>,
                        std::vector<std::pair<double, long long> >, Cmp> pq;

    const long long start_key = (long long)sx * 100 + sy;
    stamp[sx][sy] = stamp_id;
    gbest[sx][sy] = 0.0;
    parent[sx][sy] = -1;
    stamp[gx][gy] = stamp_id;                   // 终点格先初始化，避免读到上一轮的残留值
    gbest[gx][gy] = 1e18;
    parent[gx][gy] = -1;
    pq.push(std::make_pair(ASTAR_H_WEIGHT * find_distance(sx, sy, gx, gy), start_key));

    static const double DIR8A[8][2] = {
        { 1.0,     0.0    }, { 0.7071,  0.7071 },
        { 0.0,     1.0    }, {-0.7071,  0.7071 },
        {-1.0,     0.0    }, {-0.7071, -0.7071 },
        { 0.0,    -1.0    }, { 0.7071, -0.7071 }
    };

    int expanded = 0;
    bool found = false;
    while (!pq.empty()){
        const long long key = pq.top().second;
        pq.pop();
        const int cx = int(key / 100), cy = int(key % 100);
        if (cx == gx && cy == gy){ found = true; break; }
        if (++expanded > ASTAR_MAX_EXPAND) break;

        // 8 方向 × 步长 6/9/12 的落点
        for (int d = 0; d < 8; d++){
            for (int len = ASTAR_STEP_MIN; len <= ASTAR_STEP_MAX; len += ASTAR_STEP_TIER){
                const int nx = safe(cx + int(DIR8A[d][0] * len + (DIR8A[d][0] >= 0 ? 0.5 : -0.5)));
                const int ny = safe(cy + int(DIR8A[d][1] * len + (DIR8A[d][1] >= 0 ? 0.5 : -0.5)));
                if (nx == cx && ny == cy) continue;
                if (!army_can_stand(nx, ny, 1)) continue;      // 落点必须合法
                if (stamp[nx][ny] != stamp_id){
                    stamp[nx][ny] = stamp_id;
                    gbest[nx][ny] = 1e18;
                    parent[nx][ny] = -1;
                }
                const double ratio = seg_pass_ratio(cx, cy, nx, ny);
                const double cost = find_distance(cx, cy, nx, ny) * (1.0 + 3.0 * (1.0 - ratio));
                const double ng = gbest[cx][cy] + cost;
                if (ng < gbest[nx][ny] - 1e-9){
                    gbest[nx][ny] = ng;
                    parent[nx][ny] = int(key);
                    pq.push(std::make_pair(ng + ASTAR_H_WEIGHT * find_distance(nx, ny, gx, gy),
                                           (long long)nx * 100 + ny));
                }
            }
        }

        // 终点单独当一个邻居：一步范围内就收过去，保证路径能精确停在终点
        if (find_distance(cx, cy, gx, gy) <= (double)ASTAR_STEP_MAX){
            const double ratio = seg_pass_ratio(cx, cy, gx, gy);
            const double cost = find_distance(cx, cy, gx, gy) * (1.0 + 3.0 * (1.0 - ratio));
            const double ng = gbest[cx][cy] + cost;
            if (ng < gbest[gx][gy] - 1e-9){
                gbest[gx][gy] = ng;
                parent[gx][gy] = int(key);
                pq.push(std::make_pair(ng, (long long)gx * 100 + gy));
            }
        }
    }
    if (!found) return false;

    // 从终点回溯出整条路（顺序反过来）
    std::vector<Point> rev;
    int cx = gx, cy = gy;
    while (!(cx == sx && cy == sy)){
        rev.push_back(Point(cx, cy));
        const int p = parent[cx][cy];
        if (p < 0 || rev.size() > 256) return false;
        cx = p / 100; cy = p % 100;
    }
    out.assign(rev.rbegin(), rev.rend());
    return !out.empty();
}

// 集结移动：朝自己的落点走粗步长 A* 路径，一次只下一个路点。
// 细节坐标 = 块坐标 * BLOCKSIDELENGTH（不加 0.5）——跟 march_step 下命令的方式一致。
static void astar_gather_move(tagArmy& army, int gx, int gy){
    if (army.Blood <= 0) return;
    GatherPath& st = gather_path[army.SN];

    // 终点换了（集结点/落点变了）：丢掉旧路径，重新起点
    if (st.goal_x != gx || st.goal_y != gy){
        st.goal_x = gx; st.goal_y = gy;
        st.wp.clear(); st.idx = 0;
        st.no_path = false; st.resend = 0;
        st.ordered_x = -100000; st.ordered_y = -100000;
        st.stay = 0; st.last_bx = army.BlockDR; st.last_by = army.BlockUR;
        st.plan_frame = -100000;
    }

    // 粗路径失败：退回原来的直连长命令；过一阵再试一次 A*
    if (st.no_path){
        if (info.GameFrame - st.plan_frame > 150){
            st.no_path = false;
            st.plan_frame = info.GameFrame;         // 这一帧重新规划
        }else{
            open_loop_move_to(army, gx, gy, false);
            return;
        }
    }

    // 没有可用路径（没规划过 / 已经走完）：该重规划就重规划
    if (st.idx >= (int)st.wp.size()){
        if (find_distance(army.BlockDR, army.BlockUR, gx, gy) <= ASTAR_ARRIVE_R) return;   // 到位
        if (info.GameFrame - st.plan_frame < ASTAR_REPLAN_GAP) return;                     // 刚规划过，先让它走
        if (((info.GameFrame + army.SN) & 3) != 0) return;   // 错开各兵的规划帧，别几十个兵同帧一起搜
        st.plan_frame = info.GameFrame;
        if (!astar_plan_path(army.BlockDR, army.BlockUR, gx, gy, st.wp) || st.wp.empty()){
            st.no_path = true;
            st.plan_frame = info.GameFrame;
            attack_log(LOG_GATHER, "A*粗路径没找到，SN=" + QString::number(army.SN) +
                       " 退回直连（" + QString::number(army.BlockDR) + "," +
                       QString::number(army.BlockUR) + " -> " + QString::number(gx) + "," +
                       QString::number(gy) + "）");
            open_loop_move_to(army, gx, gy, false);
            return;
        }
        st.idx = 0;
    }

    // 到了当前路点就往后推
    while (st.idx < (int)st.wp.size() &&
           find_distance(army.BlockDR, army.BlockUR, st.wp[st.idx].x, st.wp[st.idx].y) <= ASTAR_ARRIVE_R){
        st.idx++;
        st.resend = 0;
    }
    if (st.idx >= (int)st.wp.size()) return;
    const Point w = st.wp[st.idx];

    // 卡住检测：只看块坐标原地不动了多少帧
    if (army.BlockDR == st.last_bx && army.BlockUR == st.last_by) st.stay++;
    else { st.stay = 0; st.last_bx = army.BlockDR; st.last_by = army.BlockUR; }

    const bool new_wp = (st.ordered_x != w.x || st.ordered_y != w.y);
    const bool stuck  = (st.stay >= ASTAR_STUCK_LIMIT);
    const bool idle_far = (army.NowState == HUMAN_STATE_IDLE) &&
                          (info.GameFrame - st.last_cmd_frame >= ASTAR_REPLAN_GAP);
    if (!new_wp && !stuck && !idle_far) return;     // 目标没变、还在走、也没卡住：不重发

    if (stuck){
        st.stay = 0;
        st.resend++;
        if (st.resend >= 2){
            // 连着两次卡住：丢掉这条路，下一帧按当前位置重新规划（还不行就回退直连）
            st.wp.clear(); st.idx = 0;
            st.plan_frame = -100000;
            st.resend = 0;
            attack_log(LOG_GATHER, "A*路点反复卡住，SN=" + QString::number(army.SN) + " 重新规划");
        }
    }

    // 细节坐标 = 块坐标 * BLOCKSIDELENGTH（不加 0.5）
    ai.HumanMove(army.SN, w.x * BLOCKSIDELENGTH, w.y * BLOCKSIDELENGTH);
    st.ordered_x = w.x; st.ordered_y = w.y;
    st.last_cmd_frame = info.GameFrame;
}

static bool gather_open_loop(){
    if (assault_started) return true;

    int alive = 0;
    int gatherers = 0;
    for (tagArmy& army : info.armies){
        if (army.Blood <= 0) continue;
        alive++;
        if (army.Sort == AT_PRIEST) continue;
        if (army.Sort != AT_STONE_THROWER) gatherers++;
    }
    if (alive < ASSAULT_MIN_ARMY) return false;

    // 尚未发现敌情时完全交给 attack() 里的 find_enemy 探路逻辑，不新增另一套探路命令。
    if (last_enemy_contact_x < 0) return false;
    if (rally_x < 0 && !choose_rally_point()) return false;

    // 祭司占集结点中心，其他人分它周围的不同落点（每个兵一个固定落点，确定后不再改）
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_PRIEST && army.Blood > 0){ unit_offset[army.SN] = Point(0, 0); break; }
    }
    // 全队各朝"自己的落点"下一条开环命令（目标不变就不重发）
    for (tagArmy& army : info.armies){
        if (army.Blood <= 0) continue;
        if (army.Sort == AT_PRIEST){
            // 祭司先过一遍危险规避；安全了就单独"归队"：空闲且离集结点 > 2.5 格才补一条命令。
            // （祭司只有一个人，不怕刷指令；这条专门修掉"开环目标不变就不重发、被挪开就回不来"。）
            if (!priest_survive_step(&army)){
                if (army.NowState == HUMAN_STATE_IDLE &&
                    find_distance(army.BlockDR, army.BlockUR, rally_x, rally_y) > 2.5){
                    ai.HumanMove(army.SN, (rally_x + 0.5) * BLOCKSIDELENGTH,
                                 (rally_y + 0.5) * BLOCKSIDELENGTH);
                }
            }
            continue;
        }
        if (army.Sort == AT_STONE_THROWER) continue;   // 投石车单独压后
        const Point g = unit_goal(army.SN, rally_x, rally_y);
        astar_gather_move(army, g.x, g.y);             // 粗步长 A*：6~12 格一段，逐点下命令
    }
    siege_keep_rear(nullptr, rally_x, rally_y);

    // 只统计，不再逐帧微操：到位人数 / 在路上人数
    int near_count = 0;
    int moving_count = 0;
    for (tagArmy& army : info.armies){
        if (army.Blood <= 0) continue;
        if (army.Sort == AT_PRIEST) continue;
        if (army.Sort == AT_STONE_THROWER) continue;
        if (army.NowState != HUMAN_STATE_IDLE) moving_count++;
        if (find_distance(army.BlockDR, army.BlockUR, rally_x, rally_y) <= COHESION_R) near_count++;
    }

    int required = int(gatherers * GATHER_RATIO + 0.5);
    if (required < 1) required = 1;

    // 集结进度：每过 25% 打一条，日志里能看出从"开始集结"到"人齐"的过程
    static int last_pct = -1;
    int pct = (near_count * 100 / required);
    if (pct > 100) pct = 100;
    if (last_pct < 0 || pct / 25 != last_pct / 25){
        last_pct = pct;
        attack_log(LOG_GATHER, "集结中: " + QString::number(near_count) + "/" +
                   QString::number(required) + " 到位（" + QString::number(pct) + "%，参战 " +
                   QString::number(gatherers) + " 人，在路上 " + QString::number(moving_count) + "）");
    }

    // 预备集结区集齐就切第二段（不再等仓库科技）：待命线 -> 进攻线，开始推进/进攻。
    if (near_count >= required){
        assault_started = true;
        last_pct = -1;
        // 待命线 -> 进攻线：按 RALLY_BACKOFF 重算一次集结点，全队从这里开始往前压。
        rally_x = -1; rally_y = -1;
        if (choose_rally_point()){
            rally_advance_frame = -1;
            attack_log(LOG_READY, "预备集结完成 + 可以进攻：集结点切到进攻线，转入开环推进/统一进攻");
        }else{
            attack_log(LOG_READY, "预备集结完成 + 可以进攻，转入开环推进/统一进攻");
        }
        return true;
    }
    return false;
}

// 让一个最靠近敌方角落的单位做探针。它没有接敌时向前探，接敌或进入威胁距离后
// 立即回到记录的初始坐标；返回后解除突击者身份，交给普通集火逻辑。
static bool run_skirmisher(tagArmy* leader){
    if (!assault_started) return false;

    // 突击者身份只在该单位死亡时解除；敌军暂时离开视野不能触发换人。
    tagArmy* skirmisher = nullptr;
    for (tagArmy& army : info.armies){
        if (army.SN == skirmisher_sn && army.Blood > 0){
            skirmisher = &army;
            break;
        }
    }
    if (skirmisher == nullptr && skirmisher_sn >= 0){
        attack_log_now("突击者阵亡，重新选择");
        skirmisher_sn = -1;
        skirmisher_retreating = false;
        skirmisher_done = false;
    }
    if (skirmisher_done) return false;

    // 探针的目标就是最终 aim（看到武器场后就是武器场），没有才退回到集结点方向/最近敌情
    const int target_x = scout_dd_x >= 0 ? scout_dd_x
        : (rally_target_x >= 0 ? rally_target_x
        : (last_enemy_contact_x >= 0 ? last_enemy_contact_x : safe(MAP_L - 1 - center_x)));
    const int target_y = scout_dd_y >= 0 ? scout_dd_y
        : (rally_target_y >= 0 ? rally_target_y
        : (last_enemy_contact_y >= 0 ? last_enemy_contact_y : safe(MAP_U - 1 - center_y)));
    if (skirmisher == nullptr){
        // 原 attack() 已经选出的队长就是突击者，保持原探路兵不变。
        if (leader == nullptr || leader->Sort == AT_PRIEST ||
            leader->Sort == AT_STONE_THROWER || leader->Blood <= 0) return false;
        skirmisher = leader;
        if (skirmisher == nullptr) return false;
        skirmisher_sn = skirmisher->SN;
        skirmisher_home_x = skirmisher->BlockDR;
        skirmisher_home_y = skirmisher->BlockUR;
        skirmisher_retreating = false;
        skirmisher_last_command_frame = -100000;
        attack_log_now("选定突击者: SN=" + QString::number(skirmisher_sn) +
                       "（" + soldier_name(skirmisher->Sort) + "）");
    }

    bool threatened = false;
    for (const tagArmy& enemy : info.enemy_armies){
        if (enemy.WorkObjectSN == skirmisher->SN ||
            find_distance(skirmisher->BlockDR, skirmisher->BlockUR,
                          enemy.BlockDR, enemy.BlockUR) <= 8.0){
            threatened = true;
            break;
        }
    }

    // 探针一路摸到目标（敌方武器场）而全程没遇到兵线 -> 判定"敌方兵线已清空"，
    // 之后全队直接扑武器场（不打箭塔）。这就是"兵线清空"的检测方式。
    if (!threatened && !skirmisher_retreating &&
        find_distance(skirmisher->BlockDR, skirmisher->BlockUR, target_x, target_y) <= PROBE_ARRIVE_R){
        probe_line_clear = true;
        enemy_wave_cleared = true;
        enemy_line_alive = false;
        enemy_line_clear_frame = -1;
        skirmisher_done = true;
        attack_log_now("探针摸到敌方武器场且全程无兵线：兵线清空，直扑武器场（不打箭塔）");
        return false;
    }

    if (threatened) skirmisher_retreating = true;
    if (skirmisher_retreating){
        if (find_distance(skirmisher->BlockDR, skirmisher->BlockUR,
                          skirmisher_home_x, skirmisher_home_y) <= 2.5){
            skirmisher_retreating = false;
            skirmisher_done = true;
            attack_log_now("突击者已退回原位，解除突击者身份");
            return false;
        }
        if (info.GameFrame - skirmisher_last_command_frame >= 8){
            ai.HumanMove(skirmisher->SN, (skirmisher_home_x + 0.5) * BLOCKSIDELENGTH,
                         (skirmisher_home_y + 0.5) * BLOCKSIDELENGTH);
            skirmisher_last_command_frame = info.GameFrame;
        }
        return true;
    }

    // 没有接敌时，突击者一次只前进几格，避免直接撞进主营。
    double dx = double(target_x - skirmisher->BlockDR);
    double dy = double(target_y - skirmisher->BlockUR);
    double len = sqrt(dx * dx + dy * dy);
    if (len > 0.001 && skirmisher->NowState == HUMAN_STATE_IDLE &&
        info.GameFrame - skirmisher_last_command_frame >= 12){
        const int step = 4;
        int tx = safe(skirmisher->BlockDR + int(dx / len * step + (dx >= 0 ? 0.5 : -0.5)));
        int ty = safe(skirmisher->BlockUR + int(dy / len * step + (dy >= 0 ? 0.5 : -0.5)));
        ai.HumanMove(skirmisher->SN, (tx + 0.5) * BLOCKSIDELENGTH,
                     (ty + 0.5) * BLOCKSIDELENGTH);
        skirmisher_last_command_frame = info.GameFrame;
    }

    // 突击者出去骗兵时，主力只往"集结线"上靠 1~2 格（不跟着往敌营压），
    // 把敌人引到集结区来打；投石车吊在队形后方。
    if (leader != nullptr){
        const int hold_x = (rally_x >= 0) ? rally_x : target_x;
        const int hold_y = (rally_y >= 0) ? rally_y : target_y;
        if (hold_x >= 0 && hold_y >= 0){
            for (tagArmy& army : info.armies){
                if (army.Blood <= 0 || army.Sort == AT_PRIEST || army.Sort == AT_STONE_THROWER ||
                    army.SN == skirmisher->SN || army.NowState != HUMAN_STATE_IDLE) continue;
                const Point g = unit_goal(army.SN, hold_x, hold_y);   // 各占集结线上一格，不再每帧换落点
                open_loop_move_to(army, g.x, g.y, false);
            }
            // 投石车统一交给 siege_keep_rear 压后（原来这里每帧重发，和开环设计冲突）
            siege_keep_rear(leader, hold_x, hold_y);
        }
    }
    return true;
}

// 进攻时固定维护最多 5 名祭司护卫。护卫名单只在成员死亡或离队时补充，
// 不会因为每帧视野变化而反复更换。
static void maintain_priest_guard(tagArmy* priest, tagArmy* leader){
    if (!assault_started || priest == nullptr || priest->Blood <= 0){
        attack_guard_sn.clear();
        return;
    }

    vector<int> alive_guard;
    for (int sn : attack_guard_sn){
        bool found = false;
        for (const tagArmy& army : info.armies){
            if (army.SN == sn && army.Blood > 0 && army.Sort != AT_PRIEST &&
                army.Sort != AT_STONE_THROWER && sn != skirmisher_sn){
                found = true;
                break;
            }
        }
        if (found) alive_guard.push_back(sn);
    }
    attack_guard_sn = alive_guard;

    // 兵线清空、武器场边上还有敌箭塔时：护卫改成"站到祭司和最近的塔之间当肉盾"，
    // 并且不把已经贴在塔下扛伤的近战拉回来（他们在扛塔，不在祭司身边）。
    int yx = -1, yy = -1, tn = 0;
    int t_sn[8], t_x[8], t_y[8];
    int shield_x = -1, shield_y = -1;
    if (wave_cleared() && enemy_siege_yard(&yx, &yy) >= 0){
        tn = yard_threat_towers(yx, yy, t_sn, t_x, t_y, 8);
        double best = 1e18;
        for (int t = 0; t < tn; t++){
            const double d = find_distance(priest->BlockDR, priest->BlockUR, t_x[t], t_y[t]);
            if (d < best){ best = d; shield_x = t_x[t]; shield_y = t_y[t]; }
        }
    }
    const bool shield_mode = (shield_x >= 0);

    while ((int)attack_guard_sn.size() < 5){
        int candidate = -1;
        double best = 1e18;
        for (const tagArmy& army : info.armies){
            if (army.Blood <= 0 || army.Sort == AT_PRIEST ||
                army.Sort == AT_STONE_THROWER || army.SN == skirmisher_sn ||
                (leader != nullptr && army.SN == leader->SN)) continue;
            if (shield_mode && !is_melee_sort(army.Sort)) continue;   // 当肉盾只派近战
            bool assigned = false;                                    // 正被派去扛塔的不当护卫
            for (size_t k = 0; k < tank_assigned_sn.size(); k++){
                if (tank_assigned_sn[k] == army.SN){ assigned = true; break; }
            }
            if (assigned) continue;
            bool tanking = false;                                     // 在塔下扛伤的不拉回来
            for (int t = 0; t < tn; t++){
                if (find_distance(army.BlockDR, army.BlockUR, t_x[t], t_y[t]) <= 6.0){
                    tanking = true;
                    break;
                }
            }
            if (tanking) continue;
            bool used = false;
            for (int sn : attack_guard_sn){
                if (sn == army.SN){ used = true; break; }
            }
            if (used) continue;
            double d = find_distance(priest->BlockDR, priest->BlockUR,
                                     army.BlockDR, army.BlockUR);
            if (candidate < 0 || d < best){
                candidate = army.SN;
                best = d;
            }
        }
        if (candidate < 0) break;
        attack_guard_sn.push_back(candidate);
    }

    const int guard_dx[5] = {-2, 2, 0, 0, -2};
    const int guard_dy[5] = { 0, 0,-2, 2, -2};
    // 有塔要挡时：方向换成"祭司 -> 最近的塔"，护卫排到祭司前面当盾牌
    double sx = 0.0, sy = 0.0;
    if (shield_mode){
        sx = double(shield_x - priest->BlockDR);
        sy = double(shield_y - priest->BlockUR);
        double slen = sqrt(sx * sx + sy * sy);
        if (slen < 0.001){ sx = 1.0; sy = 0.0; slen = 1.0; }
        sx /= slen; sy /= slen;
    }
    const int shield_off[5] = { 0, -1, 1, -2, 2 };
    auto irnd = [](double v)->int{ return int(v + (v >= 0 ? 0.5 : -0.5)); };
    for (int i = 0; i < (int)attack_guard_sn.size() && i < 5; i++){
        for (tagArmy& army : info.armies){
            if (army.SN != attack_guard_sn[i] || army.Blood <= 0) continue;
            int tx, ty;
            if (shield_mode){
                const int front = (i >= 3) ? 3 : 2;      // 前两排：距离祭司 2 / 3 格
                tx = safe(priest->BlockDR + irnd(sx * front - sy * shield_off[i]));
                ty = safe(priest->BlockUR + irnd(sy * front + sx * shield_off[i]));
            }else{
                tx = safe(priest->BlockDR + guard_dx[i]);
                ty = safe(priest->BlockUR + guard_dy[i]);
            }
            if (army.NowState == HUMAN_STATE_IDLE &&
                find_distance(army.BlockDR, army.BlockUR, tx, ty) > 2.5){
                open_loop_move_to(army, tx, ty, false);   // 开环：护卫站位目标不变就不重发
            }
            break;
        }
    }
}

// 让己方投石车优先攻击敌方投石车，目标保持到目标消失。
static void focus_enemy_siege(tagArmy* leader){
    int target_sn = -1;
    double best = 1e18;
    const int from_x = leader ? leader->BlockDR : center_x;
    const int from_y = leader ? leader->BlockUR : center_y;
    for (const tagArmy& enemy : info.enemy_armies){
        if (enemy.Sort != AT_STONE_THROWER || enemy.Blood <= 0) continue;
        double d = find_distance(from_x, from_y, enemy.BlockDR, enemy.BlockUR);
        if (target_sn < 0 || d < best){
            target_sn = enemy.SN;
            best = d;
        }
    }
    if (target_sn < 0) return;
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_STONE_THROWER && army.Blood > 0 &&
            army.NowState == HUMAN_STATE_IDLE){
            ai.HumanAction(army.SN, target_sn);
        }
    }
}

// 对已发现的敌方投石车追加定点打击，避免己方投石车因射程或路径问题停火。
static void pinpoint_enemy_siege(tagArmy* leader){
    static int last_target_sn = -1;
    static int last_strike_frame = -100000;
    int target_sn = -1;
    int target_x = -1, target_y = -1;
    double best = 1e18;
    const int from_x = leader ? leader->BlockDR : center_x;
    const int from_y = leader ? leader->BlockUR : center_y;
    for (const tagArmy& enemy : info.enemy_armies){
        if (enemy.Sort != AT_STONE_THROWER || enemy.Blood <= 0) continue;
        double d = find_distance(from_x, from_y, enemy.BlockDR, enemy.BlockUR);
        if (target_sn < 0 || d < best){
            target_sn = enemy.SN;
            target_x = enemy.BlockDR;
            target_y = enemy.BlockUR;
            best = d;
        }
    }
    if (target_sn < 0) return;
    if (target_sn == last_target_sn && info.GameFrame - last_strike_frame < 24) return;
    for (const tagArmy& army : info.armies){
        if (army.Sort != AT_STONE_THROWER || army.Blood <= 0) continue;
        ai.PinPointStrike(army.SN, (target_x + 0.5) * BLOCKSIDELENGTH,
                          (target_y + 0.5) * BLOCKSIDELENGTH);
    }
    last_target_sn = target_sn;
    last_strike_frame = info.GameFrame;
}

// 祭司优先转换投石车，其次转换高生命值单位，再回退到普通远程单位。
static void priest_priority_convert(tagArmy* priest){
    if (!assault_started || priest == nullptr || priest->Blood <= 0 ||
        priest->NowState != HUMAN_STATE_IDLE || priest->ConvertCooldown > 0) return;
    // ① 胜利条件：够得着敌方武器场、兵线已清空、且边上箭塔有近战扛着 -> 转化它
    const int yard_sn = yard_in_reach(priest);
    if (yard_sn >= 0){
        if (yard_convert_ready(priest)){
            attack_log(LOG_PRIEST_CONVERT, "祭司转化敌方武器场: SN=" + QString::number(yard_sn));
            ai.HumanAction(priest->SN, yard_sn);
        }else{
            attack_log(LOG_YARD_WAIT, "武器场已够得着，但兵线没清空/近战还没扛住箭塔：暂不转化");
        }
        return;     // 武器场在射程内就只做这一件事（要么转化，要么等清场/扛塔）
    }
    // ② 其次才是敌方部队
    int target_sn = -1;
    double best = -1e18;
    for (const tagArmy& enemy : info.enemy_armies){
        if (enemy.Blood <= 0) continue;
        double d = find_distance(priest->BlockDR, priest->BlockUR,
                                 enemy.BlockDR, enemy.BlockUR);
        // 投石车优先：稍超出射程也先压过去（和 attack() 里的祭司走位一个口径）
        const bool siege = (enemy.Sort == AT_STONE_THROWER);
        if (d > double(DIS_PRIEST) + (siege ? 4.0 : 0.0)) continue;
        double score = -d;
        if (siege) score += 10000.0;
        if (enemy.Sort == AT_PRIEST) score += 500.0;
        score += double(enemy.Blood) * 0.05;
        if (is_enemy_ranged(enemy)) score += 20.0;
        if (target_sn < 0 || score > best){
            target_sn = enemy.SN;
            best = score;
        }
    }
    if (target_sn >= 0) ai.HumanAction(priest->SN, target_sn);
}

static int defend_frame_no = -1;
static const double SIEGE_CONVERT_BONUS = 1000.0;

// 敌箭塔是不是正瞄着祭司（实现在下面，priest_guard 也要用，先声明）
static int priest_tower_locking(const tagArmy* priest);

// 祭司统一处理（defend / dodge / attack 都走这里，不造新塔，只靠自己走位）：
//   ① 射程内有敌人且不在休整期 -> 优先转化；防守时投石车（攻城武器）排最前，
//      略超出射程（最多 4 格）也先往它那边压，由引擎的"移动->攻击"阶段走进射程；
//   ② 被瞄准了（敌人 WorkObjectSN 指着祭司 / 敌箭塔 Project 指着祭司）：先沿着
//      "射手 -> 祭司"的方向往外退，退到它的射程之外，但落脚点必须仍在我方箭塔射程圈里；
//   ③ 不然就躲到"敌人 -> 箭塔 -> 祭司"一条线上（箭塔身后 3 格）；
//      箭塔全没了就回市镇中心；没敌人就回两塔之间的家；
//   ④ 站到位后再给身边残血的队友回血。
void priest_guard(){
    tagArmy* priest = nullptr;
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_PRIEST){
            priest = &army;
            priest_SN = army.SN;
            break;
        }
    }
    if (priest == nullptr) return;
    if (priest->NowState != HUMAN_STATE_IDLE) return;   // 正在转化/治疗/走路，不打断

    // 本帧是否是防守（defend）在驱动祭司；防守时投石车可以放宽一点距离
    const bool siege_first = (defend_frame_no == info.GameFrame);
    const double siege_approach = double(DIS_PRIEST) + 4.0;   // 投石车可以在射程外这么远

    // ① 能转化就转化
    int convert_target = -1;
    double best_score = 0;
    if (priest->ConvertCooldown <= 0){
        // 胜利条件是转化敌方武器场，但要等"兵线清空 + 边上箭塔有近战扛住"之后再转化：
        // 够得着但没清完/没扛住就先打别的，别急着转化。
        const int yard_sn = yard_in_reach(priest);
        if (yard_sn >= 0 && yard_convert_ready(priest)){
            convert_target = yard_sn;
            attack_log(LOG_PRIEST_CONVERT, "祭司转化敌方武器场: SN=" + QString::number(yard_sn));
        }else if (yard_sn >= 0){
            attack_log(LOG_YARD_WAIT, "武器场已够得着，但兵线没清空/近战还没扛住箭塔：暂不转化");
        }
        if (convert_target == -1){
            for (const tagArmy& enemy : info.enemy_armies){
                double dis = find_distance(priest->BlockDR, priest->BlockUR, enemy.BlockDR, enemy.BlockUR);
                const bool is_siege = (enemy.Sort == AT_STONE_THROWER);
                // 普通目标必须在转化射程内；防守时投石车放宽到 +4 格，祭司自己会走过去
                const double reach = (siege_first && is_siege) ? siege_approach : double(DIS_PRIEST);
                if (dis > reach) continue;
                double score = -dis;
                if (siege_first && is_siege)           score += SIEGE_CONVERT_BONUS;   // 防守：投石车最优先
                if (enemy.WorkObjectSN == priest->SN) score += 100;   // 正在打自己的最优先
                if (is_enemy_ranged(enemy))            score += 30;
                if (convert_target == -1 || score > best_score){
                    convert_target = enemy.SN;
                    best_score = score;
                }
            }
        }
    }
    if (convert_target != -1){
        ai.HumanAction(priest->SN, convert_target);
        return;
    }

    // ② 把附近所有敌人都当威胁收进来。只看最近/正在打自己的那一个，
    //    会出现"躲开了这个、正好撞进另一个的射程"的情况
    const double THREAT_R = 18.0;      // 这个范围内算威胁
    const int FMAX = 24;
    int foe_x[FMAX], foe_y[FMAX], foe_n = 0;
    double foe_r[FMAX];                // 每个敌人的射程（格）
    for (const tagArmy& enemy : info.enemy_armies){
        if (foe_n >= FMAX) break;
        if (find_distance(priest->BlockDR, priest->BlockUR, enemy.BlockDR, enemy.BlockUR) > THREAT_R) continue;
        foe_x[foe_n] = enemy.BlockDR;
        foe_y[foe_n] = enemy.BlockUR;
        foe_r[foe_n] = enemy_range_blocks(enemy.Sort);
        foe_n++;
    }

    // ③ 被瞄准就先"往射程外躲"，但脚不能跑出我方箭塔的保护圈：
    //    谁正瞄着祭司（敌人 WorkObjectSN == 祭司；敌箭塔 Project == 祭司）就躲谁——
    //    只要还处在它的射程威胁里（距离 < 射程 + 1），就沿"射手 -> 祭司"的延长线
    //    往外走，退到射程 + 2.5 格；已经退到射程外的就交给 ④ 的常规站位，免得来回抖。
    //    落脚点必须能站，而且还要 in_tower_cover（还没造塔时不受限）。
    {
        // 找"最够得着祭司"的那个瞄着他的射手
        int aim_x = -1, aim_y = -1;
        double aim_r = 0.0, aim_d = 0.0;
        double worst_margin = 1e18;                  // 距离 - 射程，越小越危险
        for (const tagArmy& enemy : info.enemy_armies){
            if (enemy.Blood <= 0) continue;
            if (enemy.WorkObjectSN != priest->SN) continue;      // 没瞄着祭司的不算
            const double d = find_distance(priest->BlockDR, priest->BlockUR,
                                           enemy.BlockDR, enemy.BlockUR);
            const double r = enemy_range_blocks(enemy.Sort);     // 近战按 1 格算
            if (d - r < worst_margin){
                worst_margin = d - r;
                aim_x = enemy.BlockDR; aim_y = enemy.BlockUR;
                aim_r = r; aim_d = d;
            }
        }
        const int lock_sn = priest_tower_locking(priest);        // 敌箭塔正瞄着祭司？
        if (lock_sn >= 0){
            for (const tagBuilding& b : info.enemy_buildings){
                if (b.SN != lock_sn) continue;
                const int cx = b.BlockDR + 1, cy = b.BlockUR + 1;   // 2x2 塔的中心
                const double d = find_distance(priest->BlockDR, priest->BlockUR, cx, cy);
                const double r = double(DIS_ARROWTOWER);
                if (d - r < worst_margin){
                    worst_margin = d - r;
                    aim_x = cx; aim_y = cy;
                    aim_r = r; aim_d = d;
                }
                break;
            }
        }
        if (aim_x >= 0 && worst_margin < 1.0){       // 还处在射程威胁里才往外退
            // 后退方向 = 射手 -> 祭司；两点重合就随便挑一个方向
            double dx = double(priest->BlockDR - aim_x), dy = double(priest->BlockUR - aim_y);
            double len = sqrt(dx * dx + dy * dy);
            if (len < 0.001){ dx = 0.0; dy = 1.0; len = 1.0; }
            dx /= len; dy /= len;

            // 目标：退到射手射程 + 2.5 格（已经在射程边上的，至少再往外挪 1 格）
            const double want = aim_r + 2.5;
            int bx = -1, by = -1;
            for (double d = want; d >= aim_d + 1.0 - 1e-6; d -= 1.0){
                const int tx = safe(aim_x + int(dx * d + (dx >= 0 ? 0.5 : -0.5)));
                const int ty = safe(aim_y + int(dy * d + (dy >= 0 ? 0.5 : -0.5)));
                int sx, sy;
                if (!find_standable(tx, ty, sx, sy, 1, 2)) continue;
                if (!in_tower_cover(sx, sy, (int)double(DIS_ARROWTOWER) - 1)) continue;   // 必须还在塔圈里
                if (find_distance(sx, sy, aim_x, aim_y) - aim_r < worst_margin) continue;  // 别越挪越危险
                bx = sx; by = sy;
                break;
            }
            if (bx >= 0 && find_distance(priest->BlockDR, priest->BlockUR, bx, by) > 1.5){
                ai.HumanMove(priest->SN, (bx + 0.5) * BLOCKSIDELENGTH,
                             (by + 0.5) * BLOCKSIDELENGTH);
                attack_log(LOG_PRIEST_MODE, "祭司被瞄准：沿射程反方向退，落脚点仍在箭塔圈内 " +
                           QString::number(bx) + "," + QString::number(by));
                return;
            }
        }
    }

    // ④ 站位点
    int hx = -1, hy = -1;
    if (foe_n == 0){
        hx = safe_x; hy = safe_y;                  // 没敌人：待在家（两塔之间安全点）
        if (hx <= 0 && hy <= 0){ hx = center_x; hy = center_y; }
        if (!can_pass(hx, hy)){                    // 家那格被占就找旁边的空地
            bool found = false;
            for (int r = 1; r <= 4 && !found; r++){
                for (int dx = -r; dx <= r && !found; dx++){
                    for (int dy = -r; dy <= r; dy++){
                        if (abs(dx) != r && abs(dy) != r) continue;
                        int tx = safe(hx + dx), ty = safe(hy + dy);
                        if (can_pass(tx, ty)){ hx = tx; hy = ty; found = true; break; }
                    }
                }
            }
        }
    }else{
        // 已完工的塔（最多记 4 座）取格中心，顺便算出每个敌人离最近的塔多远
        int tw_x[4], tw_y[4], tw_n = 0;
        for (tagBuilding& b : info.buildings){
            if (b.Type != BUILDING_ARROWTOWER) continue;
            if (b.Percent < 100) continue;         // 没造完的塔不能当掩体
            if (tw_n >= 4) break;
            tw_x[tw_n] = b.BlockDR + 1;            // 2x2 箭塔的中心
            tw_y[tw_n] = b.BlockUR + 1;
            tw_n++;
        }
        double tow_dis[FMAX];
        for (int i = 0; i < foe_n; i++){
            tow_dis[i] = 1e9;
            for (int t = 0; t < tw_n; t++){
                double d = find_distance(tw_x[t], tw_y[t], foe_x[i], foe_y[i]);
                if (d < tow_dis[i]) tow_dis[i] = d;
            }
        }

        // 在塔周围（没塔就在市镇中心周围）撒一圈候选点，挑
        // "离最近的敌人最远 + 有塔挡在前面 + 别离家太远"的那个点
        double best_score = -1e18;
        auto irnd = [](double v)->int{ return int(v + (v >= 0 ? 0.5 : -0.5)); };
        auto try_cell = [&](int cx, int cy, double stay_bonus){
            if (!can_pass(cx, cy)) return;
            // 只站在箭塔射程圈里（没塔时 in_tower_cover 返回 true，不受限）。
            // 半径取"射程-1"：贴上来打祭司的近战兵离它最多再差 1 格，
            // 这样连贴脸的敌人也在塔射程内，塔才真打得到
            if (!in_tower_cover(cx, cy, (int)double(DIS_ARROWTOWER) - 1)) return;
            double margin_min = 1e9;      // 离所有敌人里"最危险的那个"还差多少格（负=已经在射程里）
            int shield = 0;
            for (int i = 0; i < foe_n; i++){
                double d = find_distance(cx, cy, foe_x[i], foe_y[i]);
                double margin = d - foe_r[i];
                if (margin < margin_min) margin_min = margin;
                if (tow_dis[i] < d) shield++;      // 塔比这个点更靠近该敌人 -> 塔挡在前面
            }
            double score = margin_min + shield * 1.5
                         - find_distance(cx, cy, center_x, center_y) * 0.2
                         + stay_bonus;
            if (score > best_score){ best_score = score; hx = cx; hy = cy; }
        };
        for (int t = 0; t < tw_n; t++){
            for (int r = 2; r <= 4; r++){
                for (int a = 0; a < 16; a++){
                    double rad = a * 3.14159265 / 8.0;
                    try_cell(safe(tw_x[t] + irnd(cos(rad) * r)),
                             safe(tw_y[t] + irnd(sin(rad) * r)), 0);
                }
            }
        }
        for (int r = 1; r <= 4; r++){              // 市中心周围也撒一圈（塔被拆光了就靠这个）
            for (int a = 0; a < 16; a++){
                double rad = a * 3.14159265 / 8.0;
                try_cell(safe(center_x + irnd(cos(rad) * r)),
                         safe(center_y + irnd(sin(rad) * r)), 0);
            }
        }
        try_cell(priest->BlockDR, priest->BlockUR, 0.5);   // 原地不动加一点分，免得来回抖
        if (hx < 0){ hx = center_x; hy = center_y; }       // 实在没地方站就回市镇中心
    }

    // ⑤ 没到位先走位；到位后，只有"脱战"（身边没有敌人威胁）才回血
    if (find_distance(priest->BlockDR, priest->BlockUR, hx, hy) > 2){
        ai.HumanMove(priest->SN, (hx + 0.5) * 35.5, (hy + 0.5) * 35.5);
        return;
    }
    if (foe_n > 0) return;             // 还在交战：不回血，免得治疗把祭司拖到前线去
    int heal_target = -1;
    double heal_score = 0;
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_PRIEST) continue;
        if (army.Blood >= army.MaxBlood) continue;
        if (army.NowState != HUMAN_STATE_IDLE) continue;                // 队友自己还在跑/打，不追
        if (!in_tower_cover(army.BlockDR, army.BlockUR, 7)) continue;   // 治疗目标也留在塔圈内
        double dis = find_distance(priest->BlockDR, priest->BlockUR, army.BlockDR, army.BlockUR);
        if (dis > double(DIS_PRIEST)) continue;
        double miss = 1.0 - double(army.Blood) / double(army.MaxBlood);
        double score = miss * 10.0 - dis;                               // 越残、越近越优先
        if (heal_target == -1 || score > heal_score){
            heal_target = army.SN;
            heal_score = score;
        }
    }
    if (heal_target != -1) ai.HumanAction(priest->SN, heal_target);
}

// ===== 祭司自保：挨打 / 兵线贴脸就回撤 =====
// attack() 里祭司原本只会"吊在队长身后"，被兵线贴上也不退（它被排除在全队后撤之外，
// 后撤的门槛又是按队长离敌人多远算的）。这里补一条最高优先级：
// 只要祭司在挨打（有敌人瞄着他 / 血量在掉）或敌人贴到 PRIEST_FLEE_R 格内，就立刻
// 往回撤到集结点（集结点不够远就朝远离敌人的方向退远一点），而且不看它当前状态——
// 转化中、治疗中、走路中照样打断。
static const double PRIEST_FLEE_R = 8.0;         // 敌人进到祭司这个范围就算危险
static const int PRIEST_FLEE_HOLD_MS = 1000;     // 撤开后再消停这么久，免得马上又凑回队长身边
static const int PRIEST_FLEE_REDO_FRAMES = 8;    // 危险中最多这么久重下一次后撤命令
static bool priest_fleeing = false;              // 本帧祭司是不是在撤（撤的时候不许转化/治疗）
static int  priest_last_blood = -1;              // 上一帧血量，用来判"正在挨打"
static int  priest_flee_cmd_frame = -100000;     // 上一次下后撤命令的帧
static int  priest_hold_until_frame = -100000;   // 撤开之后保持到这一帧，别立刻回头

// 最近敌人的方位；没敌人返回 false（此时用我方市镇中心当"后方"）。
static bool nearest_enemy_xy(int from_x, int from_y, int& ex, int& ey, double& ed){
    ex = -1; ey = -1; ed = 1e18;
    for (const tagArmy& enemy : info.enemy_armies){
        if (enemy.Blood <= 0) continue;
        double d = find_distance(from_x, from_y, enemy.BlockDR, enemy.BlockUR);
        if (d < ed){ ed = d; ex = enemy.BlockDR; ey = enemy.BlockUR; }
    }
    return (ex >= 0);
}

// 保卫祭司用：找"正在打祭司的那个人"。优先 WorkObjectSN == 祭司 的敌人，其次取离祭司最近的可见敌人。
static int priest_attacker(const tagArmy* priest){
    if (priest == nullptr || priest->Blood <= 0) return -1;
    int best_sn = -1;
    double best = 1e18;
    bool best_targeting = false;
    for (const tagArmy& e : info.enemy_armies){
        if (e.Blood <= 0) continue;
        const bool targeting = (e.WorkObjectSN == priest->SN);
        const double d = find_distance(priest->BlockDR, priest->BlockUR, e.BlockDR, e.BlockUR);
        if (best_sn < 0 || (targeting && !best_targeting) ||
            (targeting == best_targeting && d < best)){
            best_sn = e.SN; best = d; best_targeting = targeting;
        }
    }
    return best_sn;
}

static const int PRIEST_HURT_HOLD_MS = 1200;   // 掉血后这么久内都算"危险"：先走，别回去转化
static const int PRIEST_LOW_HP_PCT = 40;       // 血量低于这个百分比：不再主动往前，只待在队伍最后方
static const int PRIEST_REAR_LOW_HP = 10;      // （保留）低血时吊在队长后面几格（平时是 5 格）
static const int PRIEST_BACK_OF_ARMY = 6;      // 有兵线时退到"队伍最后方"：比最靠后的队友再往后几格

// 有没有敌箭塔正瞄着祭司。引擎对箭塔保留了 Project（当前攻击目标 SN，见 tagBuilding::toEnemy），
// 所以这里能精确知道"塔在打谁"——不用再靠"谁离塔近"去猜。
// 返回正在瞄祭司的那座塔的 SN；没有返回 -1。
static int priest_tower_locking(const tagArmy* priest){
    if (priest == nullptr || priest->Blood <= 0) return -1;
    for (const tagBuilding& b : info.enemy_buildings){
        if (b.Type != BUILDING_ARROWTOWER) continue;   // 只有箭塔保留 Project，别的建筑是 -1
        if (b.Project == priest->SN) return b.SN;
    }
    return -1;
}

// 祭司此刻是不是正在转化敌方武器场（WorkObjectSN 就是那座武器场）。
static bool priest_converting_yard(const tagArmy* priest){
    if (priest == nullptr || priest->WorkObjectSN < 0) return false;
    for (const tagBuilding& b : info.enemy_buildings){
        if (b.SN == priest->WorkObjectSN && b.Type == BUILDING_SIEGE) return true;
    }
    return false;
}

// 祭司是不是处在危险里：被敌箭塔瞄着、刚掉过血、敌人正瞄着他、或敌人贴得太近。
static bool priest_in_danger(const tagArmy* priest){
    if (priest == nullptr || priest->Blood <= 0) return false;
    // 只有"正在转化武器场"时才把"又出现兵线"当危险（在中途被打断 -> 立刻中止、撤到队伍最后）；
    // 平时有兵线并不算危险，祭司照样能治疗/转化射程内的敌人——否则它就永远不转化了。
    if (enemy_line_alive && priest_converting_yard(priest)) return true;
    if (priest_tower_locking(priest) >= 0) return true;          // 敌箭塔正瞄着它
    if ((info.GameFrame - priest_hurt_frame) * TimePerFrame <= PRIEST_HURT_HOLD_MS) return true;  // 最近掉过血
    for (const tagArmy& enemy : info.enemy_armies){
        if (enemy.Blood <= 0) continue;
        if (enemy.WorkObjectSN == priest->SN) return true;      // 正在打祭司
        if (find_distance(priest->BlockDR, priest->BlockUR,
                          enemy.BlockDR, enemy.BlockUR) <= PRIEST_FLEE_R) return true;
    }
    return (priest_last_blood >= 0 && priest->Blood < priest_last_blood);   // 上一帧到现在在掉血
}

// 给祭司找一个后撤落脚点：优先集结点（只要它离最近敌人比祭司现在更远）；
// 集结点没有 / 不够远，就朝"远离最近敌人、偏向我方市镇中心"的方向退 STEP 格。
// 不管走哪条，落脚点都必须按地图校验过（海洋、建筑、资源都不能站）——集结点是当初
// 选出来时合法的，但地图会变（我方又盖了房、敌建筑刚进视野），所以这里重新过一遍。
// "队伍最后方"的落点：找离敌人最远的己方单位（不含祭司），再往它背后挪 PRIEST_BACK_OF_ARMY 格；
// 没敌人就往市中心方向退。返回 false = 没有队友可用 / 没有合法落点。
static bool priest_rear_point(const tagArmy* priest, int& out_x, int& out_y){
    int ex = -1, ey = -1; double ed = 1e18;
    const bool has_foe = nearest_enemy_xy(priest ? priest->BlockDR : center_x,
                                          priest ? priest->BlockUR : center_y, ex, ey, ed);
    int rx = -1, ry = -1; double rd = -1;
    for (const tagArmy& a : info.armies){
        if (a.Blood <= 0 || a.Sort == AT_PRIEST) continue;
        if (priest != nullptr && a.SN == priest->SN) continue;
        const double d = has_foe ? find_distance(a.BlockDR, a.BlockUR, ex, ey)
                                 : find_distance(a.BlockDR, a.BlockUR, center_x, center_y);
        if (d > rd){ rd = d; rx = a.BlockDR; ry = a.BlockUR; }
    }
    if (rx < 0) return false;
    double bx, by;
    if (has_foe){ bx = double(rx - ex); by = double(ry - ey); }        // 继续背对敌人
    else        { bx = double(center_x - rx); by = double(center_y - ry); }
    double bl = sqrt(bx * bx + by * by);
    if (bl < 0.001){ bx = 1.0; by = 0.0; bl = 1.0; }
    const int tx = safe(rx + int(bx / bl * PRIEST_BACK_OF_ARMY + (bx >= 0 ? 0.5 : -0.5)));
    const int ty = safe(ry + int(by / bl * PRIEST_BACK_OF_ARMY + (by >= 0 ? 0.5 : -0.5)));
    int sx, sy;
    if (find_standable(tx, ty, sx, sy, 0, 6)){ out_x = sx; out_y = sy; return true; }
    if (find_standable(rx, ry, sx, sy, 0, 4)){ out_x = sx; out_y = sy; return true; }  // 退无可退就贴着队友
    return false;
}

static bool priest_flee_target(const tagArmy* priest, int& out_x, int& out_y){
    if (priest == nullptr) return false;
    int ex = -1, ey = -1; double ed = 1e18;
    const bool has_foe = nearest_enemy_xy(priest->BlockDR, priest->BlockUR, ex, ey, ed);
    // ⓪ 有兵线 / 低血：退到"队伍最后方"（躲到最靠后的队友背后）
    const bool low_hp = (priest->MaxBlood > 0 &&
                         priest->Blood * 100 < priest->MaxBlood * PRIEST_LOW_HP_PCT);
    if (enemy_line_alive || low_hp){
        int sx, sy;
        if (priest_rear_point(priest, sx, sy)){ out_x = sx; out_y = sy; return true; }
    }
    // ⓪ 最高优先：被箭塔够到了 -> 直接退到那座塔的射程外一点（其他兵继续在塔下扛伤）。
    {
        double best_d = 1e18; int tx = -1, ty = -1;
        for (const tagBuilding& b : info.enemy_buildings){
            if (b.Type != BUILDING_ARROWTOWER) continue;
            const double d = find_distance(priest->BlockDR, priest->BlockUR, b.BlockDR, b.BlockUR);
            if (d < best_d){ best_d = d; tx = b.BlockDR; ty = b.BlockUR; }
        }
        const double out_r = double(DIS_ARROWTOWER) + 3.0;   // 塔射程外再留一点余量
        if (tx >= 0 && best_d <= out_r + 1.0){
            double bx = double(priest->BlockDR - tx), by = double(priest->BlockUR - ty);
            double bl = sqrt(bx * bx + by * by);
            if (bl < 0.001){ bx = 1.0; by = 0.0; bl = 1.0; }
            const int ox = safe(tx + int(bx / bl * out_r + (bx >= 0 ? 0.5 : -0.5)));
            const int oy = safe(ty + int(by / bl * out_r + (by >= 0 ? 0.5 : -0.5)));
            int sx, sy;
            if (find_standable(ox, oy, sx, sy, 0, 6)){ out_x = sx; out_y = sy; return true; }
        }
    }
    // ① 集结点：离敌人比现在更远 + 现在还站得住（find_standable 会顺手就近挪到合法格）
    if (rally_x >= 0 && rally_y >= 0){
        if (!has_foe || find_distance(rally_x, rally_y, ex, ey) > ed){
            int sx, sy;
            if (find_standable(rally_x, rally_y, sx, sy, 2, 4)){
                out_x = sx; out_y = sy;
                return true;
            }
        }
    }
    // ② 兜底：朝远离敌人 / 靠市中心的方向退，落脚点同样要过地图校验；找不到就作罢
    double dx, dy;
    if (has_foe){ dx = double(priest->BlockDR - ex); dy = double(priest->BlockUR - ey); }
    else        { dx = double(center_x - priest->BlockDR); dy = double(center_y - priest->BlockUR); }
    double len = sqrt(dx * dx + dy * dy);
    if (len < 0.001){ dx = 1.0; dy = 0.0; len = 1.0; }
    const int STEP = 10;
    int tx = safe(priest->BlockDR + int(dx / len * STEP + (dx >= 0 ? 0.5 : -0.5)));
    int ty = safe(priest->BlockUR + int(dy / len * STEP + (dy >= 0 ? 0.5 : -0.5)));
    int sx, sy;
    if (!find_standable(tx, ty, sx, sy, 2, 10)) return false;   // 附近实在没地方站
    out_x = sx; out_y = sy;
    return true;
}

// 祭司每帧的自保判断。返回 true 表示"本帧祭司在撤，后面的转化/治疗/跟队都别插手"。
// 注意：这里不看 priest->NowState——转化中/治疗中/走路中，遇险一律打断、重新下令。
static bool priest_survive_step(tagArmy* priest){
    if (priest == nullptr || priest->Blood <= 0){
        priest_last_blood = -1;
        priest_flee_cmd_frame = -100000;
        priest_hold_until_frame = -100000;
        return false;
    }
    const bool danger = priest_in_danger(priest);
    // 刚刚变危险（比如刚掉血/刚被塔瞄上）：立刻撤，不等 PRIEST_FLEE_REDO_FRAMES 那个节流
    static bool priest_danger_prev = false;
    const bool fresh_danger = (danger && !priest_danger_prev);
    priest_danger_prev = danger;
    priest_last_blood = priest->Blood;
    if (danger){                                   // 危险没解除就不断续期，别马上回头
        const int hold_frames = PRIEST_FLEE_HOLD_MS / (TimePerFrame > 0 ? TimePerFrame : 1);
        priest_hold_until_frame = info.GameFrame + (hold_frames > 0 ? hold_frames : 1);
    }
    const bool holding = (info.GameFrame < priest_hold_until_frame);
    if (!danger && !holding) return false;

    if (danger && (fresh_danger || info.GameFrame - priest_flee_cmd_frame >= PRIEST_FLEE_REDO_FRAMES)){
        int tx = -1, ty = -1;
        if (priest_flee_target(priest, tx, ty) && tx >= 0 && ty >= 0 &&
            find_distance(priest->BlockDR, priest->BlockUR, tx, ty) > 1.5){
            ai.HumanMove(priest->SN, (tx + 0.5) * BLOCKSIDELENGTH,
                         (ty + 0.5) * BLOCKSIDELENGTH);
            priest_flee_cmd_frame = info.GameFrame;
            attack_log(LOG_RETREAT, "祭司遇险回撤: " + QString::number(tx) + "," + QString::number(ty));
        }
    }
    return true;    // 撤 / 缓冲期内：本帧不让祭司转化、治疗、跟队
}

// ===== 探路 =====
// scout_dd_x / scout_dd_y（本轮最终目标）定义在文件开头，供探针和推进共用。
// 地图中心这一站是否已经走完；走完就直奔敌方角落。
static bool scout_center_done = false;

// 敌方的武器场（攻城武器厂）：本局胜利条件就是"用祭司把它转化过来"（见 MainWidget::isWin），
// 所以它是全队的最终目标。返回 SN（同时带出左上角坐标），没有就返回 -1。
static int enemy_siege_yard(int* out_x = nullptr, int* out_y = nullptr){
    int best_sn = -1;
    double best_d = 1e18;
    for (const tagBuilding& b : info.enemy_buildings){
        if (b.Type != BUILDING_SIEGE) continue;
        double d = find_distance(center_x, center_y, b.BlockDR, b.BlockUR);
        if (best_sn < 0 || d < best_d){
            best_sn = b.SN;
            best_d = d;
            if (out_x != nullptr) *out_x = b.BlockDR;
            if (out_y != nullptr) *out_y = b.BlockUR;
        }
    }
    return best_sn;
}

// ===== 兵线清空后：近战兵扛箭塔，掩护祭司转化武器场 =====
// 武器场边上可能还立着敌方箭塔，会射正在转化的祭司。做法：把近战兵贴到塔下打，
// 箭塔的仇恨就落在离它最近的近战兵身上，祭司站在后面转化就不掉血；一次派几个
// 近战"分别扛伤"，血掉多的先撤下去、换血厚的顶上。
static const int TANK_PER_TOWER   = 3;      // 每座威胁武器场的箭塔派几个近战去扛
static const double TANK_MIN_HP   = 0.5;    // 血量比例低于这个就不派新兵去顶了
static const double TANK_RETREAT_HP = 0.4;  // 已经在扛的掉到这个比例就撤下来换人
static const int PRIEST_WAIT_TOWER_MS = 6000;   // 祭司等近战扛塔最多等这么久（防卡死）
static int priest_wait_tower_frame = -1;         // 祭司压着不转化、等近战扛塔的起始帧

// 能打到武器场的敌箭塔（塔中心离武器场在射程 + 余量以内），写进 out。
static int yard_threat_towers(int yard_x, int yard_y, int* out_sn, int* out_x, int* out_y, int cap){
    int n = 0;
    for (const tagBuilding& b : info.enemy_buildings){
        if (b.Type != BUILDING_ARROWTOWER) continue;
        if (b.Percent < 100) continue;                       // 没造完的塔不攻击
        const int cx = b.BlockDR + 1, cy = b.BlockUR + 1;    // 2x2 塔的中心
        if (find_distance(cx, cy, yard_x, yard_y) > double(DIS_ARROWTOWER) + 8.0) continue;
        if (n >= cap) break;
        out_sn[n] = b.SN; out_x[n] = cx; out_y[n] = cy;
        n++;
    }
    return n;
}

// 能打到祭司的箭塔，是不是都有近战兵贴上去扛着了：贴到塔下（离塔中心 4 格内）、
// 而且比祭司更靠近塔，才算"扛住"（塔会先打离它最近的单位）。
static bool yard_towers_covered(const tagArmy* priest, int yard_x, int yard_y){
    int t_sn[8], t_x[8], t_y[8];
    const int tn = yard_threat_towers(yard_x, yard_y, t_sn, t_x, t_y, 8);
    if (tn == 0) return true;                                // 没塔，天然安全
    for (int t = 0; t < tn; t++){
        const double pt_d = (priest != nullptr && priest->Blood > 0)
            ? find_distance(priest->BlockDR, priest->BlockUR, t_x[t], t_y[t]) : 1e9;
        bool covered = false;
        for (const tagArmy& army : info.armies){
            if (army.Blood <= 0 || !is_melee_sort(army.Sort)) continue;
            const double a_d = find_distance(army.BlockDR, army.BlockUR, t_x[t], t_y[t]);
            if (a_d <= 4.0 && a_d < pt_d + 0.5){             // 贴在塔下、比祭司更靠前
                covered = true;
                break;
            }
        }
        if (!covered) return false;                          // 还有塔没人扛
    }
    return true;
}

// 是不是"该打武器场"了：① 发现了敌方武器场；② 当前没有兵线（先清兵线，别贴上去送）。
static bool yard_phase_ready(){
    int yx = -1, yy = -1;
    return (enemy_siege_yard(&yx, &yy) >= 0) && !enemy_line_alive;
}

// 祭司现在能不能上来转化武器场：
//   ① 发现了武器场  ② 没有兵线  ③ 威胁武器场的敌箭塔都被近战占住了（yard_towers_covered）。
// 等近战去占塔最多等 PRIEST_WAIT_TOWER_MS，超时就硬上，防卡死。
// （"祭司正在挨打/刚掉血"不在这里判——那由 priest_survive_step 直接拦下：先撤，本帧根本不转化。）
static bool yard_convert_ready(const tagArmy* priest){
    if (!yard_phase_ready()){
        priest_wait_tower_frame = -1;      // 还没到武器场阶段：等待计时清零
        return false;
    }
    int yx = -1, yy = -1;
    if (enemy_siege_yard(&yx, &yy) < 0) return false;
    if (yard_towers_covered(priest, yx, yy)){      // ① 塔都被近战占满 -> 可以上来转化
        priest_wait_tower_frame = -1;
        return true;
    }
    if (priest_wait_tower_frame < 0) priest_wait_tower_frame = info.GameFrame;
    return (info.GameFrame - priest_wait_tower_frame) * TimePerFrame > PRIEST_WAIT_TOWER_MS;
}

// 每帧把近战兵分配到武器场边上的敌箭塔下扛伤：返回"该扛的都扛住了"。
static bool tank_enemy_towers_for_priest(tagArmy* priest){
    tank_assigned_sn.clear();                                // 本帧重新点名
    int yard_x = -1, yard_y = -1;
    if (enemy_siege_yard(&yard_x, &yard_y) < 0) return true; // 没看到武器场
    if (enemy_line_alive) return false;                      // 还有兵线：先清兵，不管塔

    int t_sn[8], t_x[8], t_y[8];
    const int tn = yard_threat_towers(yard_x, yard_y, t_sn, t_x, t_y, 8);
    if (tn == 0) return true;

    // 逐个威胁塔派人：优先挑血厚、离塔近、空闲的近战；一个人只扛一座塔。
    std::vector<int> taken;
    for (int t = 0; t < tn; t++){
        int need = TANK_PER_TOWER;
        for (const tagArmy& army : info.armies){
            if (army.Blood <= 0 || !is_melee_sort(army.Sort)) continue;
            if (find_distance(army.BlockDR, army.BlockUR, t_x[t], t_y[t]) <= 4.0){
                need--;
                tank_assigned_sn.push_back(army.SN);         // 已经在塔下的继续算扛塔
            }
        }
        while (need-- > 0){
            tagArmy* best = nullptr;
            double best_key = -1e18;
            for (tagArmy& army : info.armies){
                if (army.Blood <= 0 || !is_melee_sort(army.Sort) || army.MaxBlood <= 0) continue;
                if (army.NowState != HUMAN_STATE_IDLE) continue;   // 只调还没动身的
                const double hp = double(army.Blood) / double(army.MaxBlood);
                if (hp < TANK_MIN_HP) continue;                    // 血太少的不派（留着换血）
                bool dup = false;
                for (size_t k = 0; k < taken.size(); k++) if (taken[k] == army.SN){ dup = true; break; }
                if (dup) continue;
                const double d = find_distance(army.BlockDR, army.BlockUR, t_x[t], t_y[t]);
                const double key = hp * 40.0 - d;                  // 血厚 + 离塔近
                if (best == nullptr || key > best_key){ best_key = key; best = &army; }
            }
            if (best == nullptr) break;                            // 没人可派了
            ai.HumanAction(best->SN, t_sn[t]);                     // 贴上去打塔 -> 塔先打他
            taken.push_back(best->SN);
            tank_assigned_sn.push_back(best->SN);
        }
    }

    // 残血近战不再"撤下来换人"了：建筑推进阶段要的是猛推——大家都钉在塔下扛，
    // 谁掉血也不退（祭司受伤才退，且只退到塔射程外，见 priest_flee_target）。

    return yard_towers_covered(priest, yard_x, yard_y);
}

// 本轮锁定目标的优先级：0=没锁，1=部队，2=建筑，3=武器场。数值大的优先——
// 武器场 > 建筑 > 部队；高优先级出现时可以顶掉低优先级的锁定，同级/更低不改。
static int scout_lock_tier = 0;

// 首次探到敌情就锁定本轮目标（武器场 > 建筑 > 部队）。锁定后不再因视野刷新改向，
// 由 find_enemy 的走位和 attack() 的队形推进共用这一套目标。
static void scout_lock(const tagArmy& army){
    // ① 敌方的武器场优先级最高：一旦看到就锁成最终 aim，之后不再改（胜利条件就是它）
    int yard_x = -1, yard_y = -1;
    if (enemy_siege_yard(&yard_x, &yard_y) >= 0){
        if (scout_lock_tier < 3 || scout_dd_x != yard_x || scout_dd_y != yard_y){
            scout_dd_x = yard_x; scout_dd_y = yard_y;
            scout_lock_tier = 3;
            attack_log(LOG_LOCK, "锁定敌方武器场（最终目标，之后不再改）: " +
                       QString::number(scout_dd_x) + "," + QString::number(scout_dd_y));
        }
        find_enemy_ = 1;
        return;
    }

    // ② 建筑优先于部队：已经锁了建筑/武器场就不再往下找（部队锁可以被建筑顶掉）
    if (scout_lock_tier >= 2) return;

    // ③ 敌方建筑（箭塔/兵营/…）：锁离队长最近的那座
    {
        double best = -1;
        int bx = -1, by = -1;
        for (const tagBuilding& b : info.enemy_buildings){
            double d = find_distance(army.BlockDR, army.BlockUR, b.BlockDR, b.BlockUR);
            if (best < 0 || d < best){ best = d; bx = b.BlockDR; by = b.BlockUR; }
        }
        if (bx >= 0){
            scout_dd_x = bx; scout_dd_y = by;
            scout_lock_tier = 2;
            attack_log(LOG_LOCK, "锁定本轮进攻目标(建筑): " + QString::number(scout_dd_x) + "," +
                       QString::number(scout_dd_y));
            find_enemy_ = 1;
            return;
        }
    }

    // ④ 视野里连敌建筑都没有（只有野战部队）才退而求其次：锁最近的敌方部队。
    //    部队会动，所以只要还没升到建筑，就跟着它刷新落点；等看到建筑再升级成建筑。
    {
        double best = -1;
        int ax = -1, ay = -1;
        for (const tagArmy& e : info.enemy_armies){
            if (e.Blood <= 0) continue;
            double d = find_distance(army.BlockDR, army.BlockUR, e.BlockDR, e.BlockUR);
            if (best < 0 || d < best){ best = d; ax = e.BlockDR; ay = e.BlockUR; }
        }
        if (ax < 0) return;                                       // 视野里什么敌情都没有
        if (scout_lock_tier >= 1 && scout_dd_x == ax && scout_dd_y == ay) return;   // 没变化
        scout_dd_x = ax; scout_dd_y = ay;
        scout_lock_tier = 1;
        attack_log(LOG_LOCK, "锁定本轮进攻目标(部队): " + QString::number(scout_dd_x) + "," +
                   QString::number(scout_dd_y));
        find_enemy_ = 1;
    }
}

// 探路被卡住后的"换一格再试"：以基准点为中心，按半径 0,1,2... 一圈圈往外取第 idx 个
// 候选点（idx = 0 就是基准点本身），参考 find_land 由近到远展开。
// 这里刻意不判地形/占用：探路目标多半还在未知（MAPPATTERN_UNKNOWN）区域，拿可通行性
// 去筛只会把候选全筛掉；能不能走到交给引擎，这里只负责把瞄准点挪开。
static const int SPIRAL_R = 12;                                    // 螺旋最大半径（格）
static const int SPIRAL_CELLS = (2 * SPIRAL_R + 1) * (2 * SPIRAL_R + 1);
static void spiral_aim(int base_x, int base_y, int idx, int& out_x, int& out_y){
    int k = idx;
    auto out_cell = [&](int dx, int dy)->bool{     // 注意：不能叫 emit，Qt 里那是关键字宏
        if (k == 0){
            out_x = safe(base_x + dx);      // 只做边界收敛，不查地形
            out_y = safe(base_y + dy);
            return true;
        }
        k--;
        return false;
    };
    for (int r = 0; r <= SPIRAL_R; r++){
        if (r == 0){
            if (out_cell(0, 0)) return;
            continue;
        }
        int x = r, y = -r;                  // 顺时针绕这一圈的边框：8r 个格子
        for (; y < r;  y++) if (out_cell(x, y)) return;
        for (; x > -r; x--) if (out_cell(x, y)) return;
        for (; y > -r; y--) if (out_cell(x, y)) return;
        for (; x < r;  x++) if (out_cell(x, y)) return;
    }
    out_x = safe(base_x);                   // 理论上到不了这儿：绕满一圈就回基准点重来
    out_y = safe(base_y);
}

// ===== 开环移动原语（要求 1 的核心，可复用）=====
// 两种模式：
//   retry_on_stuck=true （探路用）：保持"一条直达命令；卡住围绕基准点螺旋换点"（故意不判地形）。
//   retry_on_stuck=false（集结/后撤/前进/收拢/护卫用）：开环小步走——
//     以"自己->目标"为主方向迈 OPEN_LOOP_STEP 格，主方向落点不合法就依次换方向，
//     取第一个合法落点。只判落点合法性，不判到达、不判距离；单位 idle（走完一步/被挡住）就继续下一步。
static const int OPEN_LOOP_STEP = 2;                                    // 开环步进每次迈几格
static const double OPEN_LOOP_TURN[4] = { 0.0, 90.0, -90.0, 180.0 };     // 主方向 + 依次尝试的方向

struct OpenLoopMove {
    int ordered_x = -100000, ordered_y = -100000;   // 当前目标（判"目标变了重新起步"）
    int cmd_bx = -100000, cmd_by = -100000;         // 上一次下命令时所在的格
    int bx = -100000, by = -100000;                 // 卡住检测基准（上一帧的格）
    int stay = 0;                                   // 原地不动的连续帧数
    int turn = 0;                                   // 卡住后从第几个方向开始试
    bool stepping = false;                          // true = 正在用小步绕行（卡住恢复中）
    int spiral = 0;                                 // 探路用的螺旋外扩步数
};
static unordered_map<int, OpenLoopMove> open_loop_state;

// 开环步进：主方向迈 step 格，落点不合法就依次换方向（主/右/左/后），取第一个合法落点。
// 先挑"离建筑/资源 ≥2 格"的落点，挑不到再放宽到"只要不是水/建筑/资源"（can_pass）。
static bool open_loop_step(tagArmy& army, int tx, int ty, int turn){
    if (tx < 0 || ty < 0) return false;
    const double dx = double(tx - army.BlockDR);
    const double dy = double(ty - army.BlockUR);
    const double len = sqrt(dx * dx + dy * dy);
    if (len < 0.5) return false;                     // 已经站在目标格上：不再下命令
    const double ux = dx / len, uy = dy / len;
    int step = OPEN_LOOP_STEP;
    if (len < double(step)) step = int(len + 0.5);   // 剩余不足一步就瞄准目标格，别越过
    if (step < 1) step = 1;
    for (int m = 0; m < 2; m++){
        for (int i = 0; i < 4; i++){
            const double a = OPEN_LOOP_TURN[(turn + i) % 4] * 3.14159265358979 / 180.0;
            const double nx = ux * cos(a) - uy * sin(a);
            const double ny = ux * sin(a) + uy * cos(a);
            const int cx = safe(army.BlockDR + int(nx * step + (nx >= 0 ? 0.5 : -0.5)));
            const int cy = safe(army.BlockUR + int(ny * step + (ny >= 0 ? 0.5 : -0.5)));
            if (cx == army.BlockDR && cy == army.BlockUR) continue;
            if (m == 0){ if (!army_can_stand(cx, cy, 2)) continue; }
            else       { if (!can_pass(cx, cy)) continue; }
            ai.HumanMove(army.SN, (cx + 0.5) * BLOCKSIDELENGTH, (cy + 0.5) * BLOCKSIDELENGTH);
            return true;
        }
    }
    return false;
}

static void open_loop_move_to(tagArmy& army, int tx, int ty, bool retry_on_stuck){
    if (army.Blood <= 0) return;
    OpenLoopMove& st = open_loop_state[army.SN];

    // 卡住检测：只看 blockDR/blockUR 原地不动了多少帧
    if (army.BlockDR == st.bx && army.BlockUR == st.by) st.stay++;
    else { st.stay = 0; st.bx = army.BlockDR; st.by = army.BlockUR; }

    if (retry_on_stuck){
        // —— 探路：一条直达命令；卡住围绕基准点螺旋换点（故意不判地形）——
        const bool new_target = (st.ordered_x != tx || st.ordered_y != ty);
        const bool stuck = (st.stay >= OPEN_LOOP_STUCK_LIMIT);
        if (stuck) st.stay = 0;
        if (!new_target && !stuck) return;
        int aim_x = tx, aim_y = ty;
        if (!new_target && stuck){
            st.spiral++;
            if (st.spiral >= SPIRAL_CELLS) st.spiral = 0;   // 绕满一大圈就回基准点重来
            spiral_aim(tx, ty, st.spiral, aim_x, aim_y);
            ai.DebugText("探路卡住，螺旋换点: " + QString::number(aim_x) + "," + QString::number(aim_y));
        }else{
            st.spiral = 0;
        }
        ai.HumanMove(army.SN, (aim_x + 0.5) * BLOCKSIDELENGTH, (aim_y + 0.5) * BLOCKSIDELENGTH);
        st.ordered_x = tx; st.ordered_y = ty;
        st.stay = 0;
        return;
    }

    // —— 非探路：正常用 find_enemy 思路（一条直达终点的长命令，交给引擎全局寻路）；
    //    卡住才改小步绕行，绕出来（卡住解除）立刻回到直达终点的长命令。——
    auto direct_order = [&](){
        ai.HumanMove(army.SN, (tx + 0.5) * BLOCKSIDELENGTH, (ty + 0.5) * BLOCKSIDELENGTH);
        st.cmd_bx = army.BlockDR; st.cmd_by = army.BlockUR;
    };

    if (st.ordered_x != tx || st.ordered_y != ty){   // 目标换了：重新起步，走直达
        st.ordered_x = tx; st.ordered_y = ty;
        st.stepping = false;
        st.turn = 0;
        st.stay = 0;
        direct_order();
        return;
    }

    if (!st.stepping){
        // 正常执行那条长命令；只有原地不动够久（真卡住）才介入
        if (st.stay < OPEN_LOOP_STUCK_LIMIT) return;
        if (find_distance(army.BlockDR, army.BlockUR, tx, ty) <= 2.0){
            st.stay = 0;                             // 已经到位：站着不动不算卡住
            return;
        }
        st.stay = 0;
        st.stepping = true;
        st.turn = (st.turn + 1) % 4;                 // 换个方向档起步
        st.cmd_bx = army.BlockDR; st.cmd_by = army.BlockUR;
        ai.DebugText(QString("[进攻] 开环卡住，改小步绕行: SN=") + QString::number(army.SN) +
                     "（" + soldier_name(army.Sort) + "） 卡在 " +
                     QString::number(army.BlockDR) + "," + QString::number(army.BlockUR) +
                     " 目标 " + QString::number(tx) + "," + QString::number(ty));
    }else{
        // 小步绕行中：走完一步（idle）且确实挪动了 -> 卡住解除，回到直达
        if (army.NowState != HUMAN_STATE_IDLE) return;
        const bool moved = (army.BlockDR != st.cmd_bx || army.BlockUR != st.cmd_by);
        if (moved){
            st.stepping = false;
            st.turn = 0;
            st.stay = 0;
            ai.DebugText(QString("[进攻] 卡住解除，恢复直达目标: SN=") + QString::number(army.SN));
            direct_order();
            return;
        }
        if (st.stay < OPEN_LOOP_STUCK_LIMIT) return;  // 刚下过这一小步，等它动
        st.stay = 0;
        st.turn = (st.turn + 1) % 4;
    }
    if (open_loop_step(army, tx, ty, st.turn)){          // 小步绕行：下一格
        st.cmd_bx = army.BlockDR; st.cmd_by = army.BlockUR;
    }
}

// 对传入的 army 执行探路：先压向地图中心，再摸到敌方角落，一旦探到敌情就压向锁定的目标。
// 记这个单位的位置：连续 STAY_LIMIT(20) 帧一点没动，就说明这条路走不通——把瞄准点绕基准
// 目标螺旋外扩一格再试（spiral_aim），而不是对同一个点重发命令干等。
void find_enemy(tagArmy army){
    // 1) 首次探到敌情就锁定最终目标
    scout_lock(army);

    // 2) 探路走向：先地图中心，再敌方角落
    const int center_goal_x = safe(MAP_L - 1 - center_x);
    const int center_goal_y = safe(MAP_U - 1 - center_y);
    const int edge_goal_x = (center_x < 50) ? (MAP_L - 1) : 0;
    const int edge_goal_y = (center_y < 50) ? (MAP_U - 1) : 0;

    const int bx = army.BlockDR;
    const int by = army.BlockUR;

    // 3) 基准点：锁定目标 > 地图中心（到了就换敌方角落）> 敌方角落
    int base_x, base_y;
    if (scout_dd_x >= 0){
        base_x = scout_dd_x;
        base_y = scout_dd_y;
    }else if (!scout_center_done){
        if (find_distance(bx, by, center_goal_x, center_goal_y) <= 4.0){
            scout_center_done = true;       // 走到地图中心就算完成这一站
            ai.DebugText(QString("探路到达地图中心，转向敌方角落"));
        }
        base_x = scout_center_done ? edge_goal_x : center_goal_x;
        base_y = scout_center_done ? edge_goal_y : center_goal_y;
    }else{
        base_x = edge_goal_x;
        base_y = edge_goal_y;
    }

    // 4) 开环下发：目标没变就不重发；卡住围绕基准点螺旋换点（复用统一原语）
    open_loop_move_to(army, base_x, base_y, true);
}

// 防御函数
void defend(){
    defend_frame_no = info.GameFrame;   // 告诉 priest_guard：本帧是防守，投石车优先转化
    int protect_priest = 0;
    for (tagArmy& enemy : info.enemy_armies){
        if (enemy.WorkObjectSN == priest_SN){
            if (is_enemy_ranged(enemy)){
                protect_priest = 1;
            }else{
                protect_priest = 2;
            }
        }
        if (is_enemy_ranged(enemy) && !protect_priest){
            protect_priest = 3;
        }
    }// 优先保护祭司
    const int tower_r2 = (int)double(DIS_ARROWTOWER) * (int)double(DIS_ARROWTOWER);
    // ① 箭塔 -- 优先打瞄准祭司的敌人，找不到就退回打射程内最近的敌人
    for (tagBuilding& tower : info.buildings){
        if (tower.Type != BUILDING_ARROWTOWER) continue;
        if (tower.Percent < 100) continue;              // 没造完不能攻击
        int prime = -1, prime_d2 = 0;          // 优先目标：正在打祭司的敌人
        int fallback = -1, fallback_d2 = 0;    // 兜底目标：射程内最近的敌人
        int siege_prime = -1, siege_prime_d2 = 0;      // 投石车：最弱优先级（留着给祭司转化）
        int siege_fallback = -1, siege_fallback_d2 = 0;
        bool locked = false;                   // 已瞄准的敌人是否仍在射程内
        int locked_sort = -1;                  // 锁着的是不是投石车
        for (const tagArmy& enemy : info.enemy_armies){
            const int dx = enemy.BlockDR - tower.BlockDR;
            const int dy = enemy.BlockUR - tower.BlockUR;
            const int d2 = dx * dx + dy * dy;
            if (enemy.SN == tower.Project && d2 <= tower_r2){                 // 只有还在射程内才算锁定
                locked = true;
                locked_sort = enemy.Sort;
            }
            if (d2 > tower_r2) continue;                                      // 射程外不参与选择
            const bool is_siege = (enemy.Sort == AT_STONE_THROWER);           // 投石车排最后
            if (is_siege){
                if (siege_fallback == -1 || d2 < siege_fallback_d2){
                    siege_fallback = enemy.SN;
                    siege_fallback_d2 = d2;
                }
            }else if (fallback == -1 || d2 < fallback_d2){
                fallback = enemy.SN;
                fallback_d2 = d2;
            }
            if (enemy.WorkObjectSN == priest_SN &&
                (protect_priest != 1 || is_enemy_ranged(enemy))){
                if (is_siege){
                    if (siege_prime == -1 || d2 < siege_prime_d2){
                        siege_prime = enemy.SN;
                        siege_prime_d2 = d2;
                    }
                }else if (prime == -1 || d2 < prime_d2){
                    prime = enemy.SN;
                    prime_d2 = d2;
                }
            }
        }
        // 瞄准的那个还在射程内 -> 不换、不重下；唯一例外：锁着投石车，而射程里有更该打的
        if (locked && !(locked_sort == AT_STONE_THROWER && (prime != -1 || fallback != -1))) continue;
        // 优先级：打祭司的敌人 > 射程内最近敌人 > 打祭司的投石车 > 最近投石车（投石车最弱）
        int target = (prime != -1) ? prime
            : (fallback != -1) ? fallback
            : (siege_prime != -1) ? siege_prime
            : siege_fallback;
        if (target != -1) ai.HumanAction(tower.SN, target);    // 新锁定/换目标（会自动撤销旧关系）
        else if (tower.Project != -1) ai.BuildingAction(tower.SN, 0);   // 目标已出射程 -> 撤销瞄准
    }
    // ② 军队：同样只遍历视野内的敌人；只在空闲时才下命令，避免打断已在执行的攻击
    //    （祭司不在这里处理，统一交给 priest_guard()：能转化就转化，否则躲箭塔背后）
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_PRIEST) continue;
        if (army.NowState != HUMAN_STATE_IDLE) continue;
        int target = -1;
        int siege_target = -1;                 // 投石车：最弱优先级（留给祭司转化）
        for (const tagArmy& enemy : info.enemy_armies){
            if (!is_restricted(enemy)) continue;   // 只打市镇中心 DEFEND_SEARCH_R 格以内的敌人
            bool match = false;
            if (protect_priest == 1){
                match = (enemy.WorkObjectSN == priest_SN && is_enemy_ranged(enemy));
            }else if (protect_priest == 2){
                match = (enemy.WorkObjectSN == priest_SN);
            }else{
                match = true;
            }
            if (!match) continue;
            if (enemy.Sort == AT_STONE_THROWER){   // 投石车排最后：有别的目标就不打它
                if (siege_target == -1) siege_target = enemy.SN;
                continue;
            }
            if (target == -1) target = enemy.SN;
        }
        if (target == -1) target = siege_target;   // 实在没别的目标，才打投石车
        if (target != -1) ai.HumanAction(army.SN, target);
    }
    // ③ 军队：视野里没有"够得着"的敌人（没有敌人，或敌人都在 DEFEND_SEARCH_R 之外）时围着祭司待命
    bool enemy_attackable = false;
    for (const tagArmy& enemy : info.enemy_armies){
        if (is_restricted(enemy)){ enemy_attackable = true; break; }
    }
    if (!enemy_attackable){
        int priest_x = -1, priest_y = -1;
        for (tagArmy& army : info.armies){
            if (army.Sort == AT_PRIEST){
                priest_x = army.BlockDR;
                priest_y = army.BlockUR;
            }
            if (army.Sort == AT_BOWMAN){
                find_enemy(army);
            }
        }
        if (priest_x >= 0 && priest_y >= 0){
            const int dx4[4] = { 0,  0, -1, 1};
            const int dy4[4] = {-1,  1,  0, 0};
            int idx = 0;
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_PRIEST) continue;
                if (army.NowState != HUMAN_STATE_IDLE) continue;
                int tx = priest_x + dx4[idx % 4];
                int ty = priest_y + dy4[idx % 4];
                idx++;
                if (tx < 0 || tx >= 100 || ty < 0 || ty >= 100) continue;
                if (my_map[tx][ty] != 0) continue;
                if (find_distance(army.BlockDR, army.BlockUR, tx, ty) < 6) continue;
                ai.HumanMove(army.SN, tx * 35.5, ty * 35.5);
            }
        }
    }
    // ④ 祭司：统一处理（有敌人先转化——防守时投石车排最前，否则躲箭塔背后/回市镇中心，站到位再回血）
    //    第一阶段人少时祭司要出去探路（explore），这里不抢它的操作
    if (!(now_stage == STAGE_FIRST && int(info.Human_Num) < 16)){
        priest_guard();
    }

}

// ===== 祭司探路状态 =====
static int explore_index = 0;          // 当前巡逻点下标
static double explore_last_x = -1;     // 上一次下发的目标点
static double explore_last_y = -1;
static const double EXPLORE_RADIUS = 12.0;   // 9 个大格
// 8 个方向的单位向量（含对角）
static const double DIR8[8][2] = {
    { 1,  0}, { 1,  1}, { 0,  1}, {-1,  1},
    {-1,  0}, {-1, -1}, { 0, -1}, { 1, -1}
};
// 计算第 idx 个巡逻点（以中心为圆心，半径 R）
void get_explore_point(int idx, double& px, double& py){
    px = safe(int(center_x + DIR8[idx][0] * EXPLORE_RADIUS));
    py = safe(int(center_y + DIR8[idx][1] * EXPLORE_RADIUS));
}
// ===== 开局探路：先绕市镇中心半径 EXPLORE_RADIUS 的 4 个点走一趟，再去遍历资源 =====
static bool explore_corner_done = false;   // 4 个点是否已经走完（走完就一直走下面的资源遍历）
static int  explore_corner_index = 0;      // 正在走第几个点（0~3）
static double corner_stuck_x = -1;         // 走 4 个点时的卡死检测
static double corner_stuck_y = -1;
static int    corner_stuck_cnt = 0;
// 东南西北 4 个方向
static const int DIR4[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
// 计算绕市镇中心第 idx 个点（半径 EXPLORE_RADIUS，坐标夹在 0~99 内）
void get_corner_point(int idx, double& px, double& py){
    px = safe(center_x + DIR4[idx][0] * int(EXPLORE_RADIUS));
    py = safe(center_y + DIR4[idx][1] * int(EXPLORE_RADIUS));
}
// ===== 探路硬性范围：祭司不可以离开市镇中心半径 EXPLORE_MAX_R 的圈 =====
static const double EXPLORE_MAX_R = 16.0;
// 目标点是否在允许的圈内
bool in_explore_range(double px, double py){
    return find_distance(center_x, center_y, int(px), int(py)) <= EXPLORE_MAX_R;
}
// 万一目标点超出圈，就沿"中心 -> 目标"方向拉回到圈上
void clamp_explore_point(double& px, double& py){
    double dx = px - center_x, dy = py - center_y;
    double d = sqrt(dx * dx + dy * dy);
    if (d > EXPLORE_MAX_R && d > 0.001){
        px = center_x + dx / d * EXPLORE_MAX_R;
        py = center_y + dy / d * EXPLORE_MAX_R;
    }
}
// ===== 资源群：同类的资源相隔 CLUSTER_RADIUS 格以内算作一群（可以扩散），每群只访问左上角、右下角两个顶点 =====
static const int CLUSTER_RADIUS = 4;         // "半径4格以内"
static std::vector<Point> explore_points;    // 每帧按当前可见资源重建的顶点表

// 顶点上一般压着资源/树，站不住就挪到旁边最近能站的一格（半径 1~2 圈里找）
void explore_adjust_point(double& tx, double& ty){
    if (can_pass(int(tx), int(ty))) return;
    for (int r = 1; r <= 2; r++){
        for (int dx = -r; dx <= r; dx++){
            for (int dy = -r; dy <= r; dy++){
                if (abs(dx) != r && abs(dy) != r) continue;
                int nx = int(tx) + dx, ny = int(ty) + dy;
                if (nx < 0 || ny < 0 || nx >= MAP_L || ny >= MAP_U) continue;
                if (can_pass(nx, ny)){ tx = nx; ty = ny; return; }
            }
        }
    }
}

// 收集当前可见资源，同类型且相隔 <= CLUSTER_RADIUS 的一路连成群，取每群的左上角、右下角当顶点
void explore_build_points(){
    explore_points.clear();
    int n = (int)info.resources.size();
    if (n <= 0){                                  // 一个可见资源都没有 -> 退回原来那 8 个巡逻点
        for (int i = 0; i < 8; i++){
            double px = 0, py = 0;
            get_explore_point(i, px, py);
            explore_points.push_back(Point(int(px), int(py)));
        }
        return;
    }
    std::unordered_map<int, std::vector<int>> bucket;   // 按 CLUSTER_RADIUS 分桶，省得两两比较
    for (int i = 0; i < n; i++){
        int bx = info.resources[i].BlockDR / CLUSTER_RADIUS;
        int by = info.resources[i].BlockUR / CLUSTER_RADIUS;
        bucket[bx * 1000 + by].push_back(i);
    }
    std::vector<char> used(n, 0);
    std::vector<Point> corners;
    for (int s = 0; s < n; s++){
        if (used[s]) continue;
        std::vector<int> stack;
        stack.push_back(s);
        used[s] = 1;
        int minx = info.resources[s].BlockDR, maxx = minx;
        int miny = info.resources[s].BlockUR, maxy = miny;
        while (!stack.empty()){                   // 从这一颗开始扩散，同类型且在半径内的都并进来
            int i = stack.back();
            stack.pop_back();
            int bx = info.resources[i].BlockDR, by = info.resources[i].BlockUR;
            if (bx < minx) minx = bx;
            if (bx > maxx) maxx = bx;
            if (by < miny) miny = by;
            if (by > maxy) maxy = by;
            for (int dx = -1; dx <= 1; dx++){
                for (int dy = -1; dy <= 1; dy++){
                    auto it = bucket.find((bx / CLUSTER_RADIUS + dx) * 1000 + (by / CLUSTER_RADIUS + dy));
                    if (it == bucket.end()) continue;
                    for (size_t k = 0; k < it->second.size(); k++){
                        int j = it->second[k];
                        if (used[j]) continue;
                        if (info.resources[j].Type != info.resources[i].Type) continue;   // 同类才算一群
                        int ddx = info.resources[j].BlockDR - bx;
                        int ddy = info.resources[j].BlockUR - by;
                        if (ddx * ddx + ddy * ddy > CLUSTER_RADIUS * CLUSTER_RADIUS) continue;
                        used[j] = 1;
                        stack.push_back(j);
                    }
                }
            }
        }
        corners.push_back(Point(minx, miny));     // 左上角顶点
        corners.push_back(Point(maxx, maxy));     // 右下角顶点
    }
    sort(corners.begin(), corners.end(), [](const Point& a, const Point& b){   // 从上到下、从左到右排好
        if (a.y != b.y) return a.y < b.y;
        return a.x < b.x;
    });
    explore_points = corners;
}
// 走访资源用的状态：这一轮已经走到的资源 SN / 当前目标 / 卡死检测
static std::set<int> visit_done;        // 这一轮已经走到的资源 SN
static int visit_target_sn = -1;        // 当前要去的资源 SN
static double visit_stuck_x = -1;       // 上一帧祭司所在格（卡死检测）
static double visit_stuck_y = -1;
static int visit_stuck_cnt = 0;
void explore(){
    // 1. 找祭司
       tagArmy* flamen = nullptr;
       for (tagArmy& army : info.armies){
           if (army.Sort == AT_PRIEST){
               flamen = &army;
               priest_SN = army.SN;
               break;
           }
       }
       if (flamen == nullptr) return;   // 还没祭司，直接返回

       // 2. 当前巡逻点
       double tx, ty;
       get_explore_point(explore_index, tx, ty);

       // 当前点不可用 -> 顺时针换方向，最多试 8 次
       int tries = 0;
       while (((*info.theMap)[int(tx)][int(ty)].type != MAPPATTERN_GRASS || my_map[(int)tx][(int)ty] != 0) && tries < 8){
           explore_index = (explore_index + 1) % 8;
           get_explore_point(explore_index, tx, ty);
           tries++;
       }

       // 8 个方向都不可用 -> 回中心
       if (tries >= 8){
           tx = center_x;
           ty = center_y;
       }

       // 3. 判断是否到达当前点（用格子坐标算距离）
       double dist = find_distance(flamen->BlockDR, flamen->BlockUR, tx, ty);
       if (dist <= 3){
           // 到达 -> 切换到下一个巡逻点
           explore_index = (explore_index + 1) % 8;
           get_explore_point(explore_index, tx, ty);
       }

       // 4. 如果目标点和上次下发的一样，且祭司正在走，就不用重复下令
       if (fabs(tx - explore_last_x) < 0.01 && fabs(ty - explore_last_y) < 0.01){
           // 目标没变，但祭司可能已经停了（被打断等），补一次指令
           if (flamen->NowState == HUMAN_STATE_IDLE){
               ai.HumanMove(flamen->SN, tx* 35.5, ty* 35.5);
           }
           return;
       }

       // 5. 下发新目标
       ai.DebugText("祭司大人要走到 " + QString::number(tx) + "," + QString::number(ty));
       ai.HumanMove(flamen->SN, tx* 35.5, ty* 35.5);
       explore_last_x = tx;
       explore_last_y = ty;

}
// 祭司逃跑策略
int arrow_allowed = 0;
void dodge(){
    // 1. 找到两个箭塔之间的位置
    double base_x = center_x, base_y = center_y;  // 默认躲回主城
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    bool found = false;
    for (tagBuilding& building : info.buildings){
        if (building.Type == BUILDING_ARROWTOWER){
            x1 = building.BlockDR;
            y1 = building.BlockUR;
            found = true;
            break;
        }
    }
    for (tagBuilding& building : info.buildings){
        if (building.Type == BUILDING_ARROWTOWER && building.BlockDR != x1){
            x2 = building.BlockDR;
            y2 = building.BlockUR;
            found = true;
            break;
        }
    }
    if (!found){
        ai.DebugText("没有箭塔我跑什么跑");
        safe_x = center_x;      // 没塔就把"家"记成市镇中心
        safe_y = center_y;
        priest_guard();         // 祭司自己判断：有敌人又没塔 -> 回市镇中心
        return;
    }  // 没有箭塔就别乱跑，或者直接躲回 center
    if ((x1 && y1) && (x2 && y2)){
        base_x = (x1 + x2)/2.0 + 1;
        base_y = (y1 + y2)/2.0 + 1;
    }else if (x1 && y1){
        base_x = x1;
        base_y = y1;
    }else if (x2 && y2){
        base_x = x2;
        base_y = y2;
    }else{
        base_x = center_x;
        base_y = center_y;
    }
    safe_x = base_x;
    safe_y = base_y;

    // 祭司统一处理：能转化就转化，否则躲到"敌人 -> 箭塔 -> 祭司"一条线上（塔后 3 格），
    // 站到位再回血；塔没了就回市镇中心
    priest_guard();
}
void army_prepare(){
    int army_count = 0;
    static int army_num = 0;
    for (tagArmy& army : info.armies){
        army_count++;
    }
    if (army_num < army_count){
        army_num = army_count;
        ai.DebugText("当前人口:" + QString::number(info.Human_Num) + "  军队数量:" + QString::number(army_num));
    }
    // 4个复合弓兵，4个骑兵，4个阔剑兵，4个战车弓箭兵，4个战车，4个方阵兵
    for (tagBuilding& building : info.buildings){
        if (now_stage == STAGE_THIRD) break;   // 第三阶段改用下面的"各个兵种轮流造"
        if (building.Type == BUILDING_RANGE){
            int count = 0;
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_COMPOSITE_BOWMAN){
                    count++;
                }
            }
            if (count < 4 && (building.ProjectPercent <= 0 || building.ProjectPercent>= 100) && info.Meat >= BUILDING_RANGE_CREATE_COMPOSITE_BOWMAN_FOOD && info.Gold >= BUILDING_RANGE_CREATE_COMPOSITE_BOWMAN_GOLD){
                ai.BuildingAction(building.SN, BUILDING_RANGE_CREATE_COMPOSITE_BOWMAN);
            }
        }
        if (building.Type == BUILDING_STABLE){
            int count = 0;
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_CAVALRY){
                    count++;
                }
            }
            if (count < 4 && (building.ProjectPercent <= 0 || building.ProjectPercent>= 100) && info.Meat >= BUILDING_STABLE_CREATE_CAVALRY_FOOD && info.Gold >= BUILDING_STABLE_CREATE_CAVALRY_GOLD){
                ai.BuildingAction(building.SN, BUILDING_STABLE_CREATE_CAVALRY);
            }
        }
        if (building.Type == BUILDING_ARMYCAMP){
            int count = 0;
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_BROADSWORDSMAN){
                    count++;
                }
            }
            if (count < 4 && (building.ProjectPercent <= 0 || building.ProjectPercent>= 100) && info.Meat >= BUILDING_ARMYCAMP_CREATE_BROADSWORD_FOOD && info.Gold >= BUILDING_ARMYCAMP_CREATE_BROADSWORD_GOLD){
                ai.BuildingAction(building.SN, BUILDING_ARMYCAMP_CREATE_BROADSWORD);
            }
        }
        if (building.Type == BUILDING_RANGE){
            int count = 0;
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_CHARIOT_ARCHER){
                    count++;
                }
            }
            if (count < 4 && (building.ProjectPercent <= 0 || building.ProjectPercent>= 100) && info.Meat >= BUILDING_RANGE_CREATE_CHARIOT_ARCHER_FOOD && info.Wood >= BUILDING_RANGE_CREATE_CHARIOT_ARCHER_WOOD){
                ai.BuildingAction(building.SN, BUILDING_RANGE_CREATE_CHARIOT_ARCHER);
            }
        }
        if (building.Type == BUILDING_STABLE){
            int count = 0;
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_CHARIOT){
                    count++;
                }
            }
            if (count < 4 && (building.ProjectPercent <= 0 || building.ProjectPercent>= 100) && info.Meat >= BUILDING_STABLE_CREATE_CHARIOT_FOOD && info.Wood >= BUILDING_STABLE_CREATE_CHARIOT_WOOD){
                ai.BuildingAction(building.SN, BUILDING_STABLE_CREATE_CHARIOT);
            }
        }
        if (building.Type == BUILDING_COLLAGE){
            int count = 0;
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_HOPLITE){
                    count++;
                }
            }
            if (count < 4 && (building.ProjectPercent <= 0 || building.ProjectPercent>= 100) && info.Meat >= BUILDING_COLLAGE_CREATE_HOPLITE_FOOD && info.Gold >= BUILDING_COLLAGE_CREATE_HOPLITE_GOLD){
                ai.BuildingAction(building.SN, BUILDING_COLLAGE_CREATE_HOPLITE);
            }
        }

    }
    // 最终阶段：各个兵种轮流造 —— 每个兵营一次只下一单，按类型轮换
    //（钱不够就顺延到下一种），这样复合弓/战车弓、骑兵/战车都能轮着出；
    // 以前同帧发多条指令会被 Core 按 self 去重、只剩最后一条
    if (now_stage == STAGE_THIRD){
        static int rot_range = 0, rot_stable = 0;
        if (int(info.Human_Num) < info.Human_MaxNum){
            for (tagBuilding& building : info.buildings){
                if (building.ProjectPercent > 0 && building.ProjectPercent < 100) continue;   // 兵营正忙
                if (building.Type == BUILDING_RANGE){
                    for (int k = 0; k < 2; k++){
                        int pick = (rot_range + k) % 2;
                        if (pick == 0){
                            if (info.Meat >= BUILDING_RANGE_CREATE_COMPOSITE_BOWMAN_FOOD &&
                                info.Gold >= BUILDING_RANGE_CREATE_COMPOSITE_BOWMAN_GOLD){
                                ai.BuildingAction(building.SN, BUILDING_RANGE_CREATE_COMPOSITE_BOWMAN);
                                rot_range = 1;
                                break;
                            }
                        }else{
                            if (info.Meat >= BUILDING_RANGE_CREATE_CHARIOT_ARCHER_FOOD &&
                                info.Wood >= BUILDING_RANGE_CREATE_CHARIOT_ARCHER_WOOD){
                                ai.BuildingAction(building.SN, BUILDING_RANGE_CREATE_CHARIOT_ARCHER);
                                rot_range = 0;
                                break;
                            }
                        }
                    }
                }else if (building.Type == BUILDING_STABLE){
                    for (int k = 0; k < 2; k++){
                        int pick = (rot_stable + k) % 2;
                        if (pick == 0){
                            if (info.Meat >= BUILDING_STABLE_CREATE_CAVALRY_FOOD &&
                                info.Gold >= BUILDING_STABLE_CREATE_CAVALRY_GOLD){
                                ai.BuildingAction(building.SN, BUILDING_STABLE_CREATE_CAVALRY);
                                rot_stable = 1;
                                break;
                            }
                        }else{
                            if (info.Meat >= BUILDING_STABLE_CREATE_CHARIOT_FOOD &&
                                info.Wood >= BUILDING_STABLE_CREATE_CHARIOT_WOOD){
                                ai.BuildingAction(building.SN, BUILDING_STABLE_CREATE_CHARIOT);
                                rot_stable = 0;
                                break;
                            }
                        }
                    }
                }else if (building.Type == BUILDING_ARMYCAMP){
                    if (info.Meat >= BUILDING_ARMYCAMP_CREATE_BROADSWORD_FOOD &&
                        info.Gold >= BUILDING_ARMYCAMP_CREATE_BROADSWORD_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_ARMYCAMP_CREATE_BROADSWORD);
                    }
                }else if (building.Type == BUILDING_COLLAGE){
                    if (info.Meat >= BUILDING_COLLAGE_CREATE_HOPLITE_FOOD &&
                        info.Gold >= BUILDING_COLLAGE_CREATE_HOPLITE_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_COLLAGE_CREATE_HOPLITE);
                    }
                }else if (building.Type == BUILDING_SIEGE){
                    int count = 0;
                    for (tagArmy& army : info.armies){
                        if (army.Sort == AT_STONE_THROWER) count++;
                    }
                    if (count < 4 && info.Wood >= BUILDING_SIEGE_CREATE_STONE_THROWER_WOOD &&
                        info.Gold >= BUILDING_SIEGE_CREATE_STONE_THROWER_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_SIEGE_CREATE_STONE_THROWER);
                    }
                }
            }
        }

        // 仓库研发：状态机（不用任何计时器）
        //   · 科技是全局的，所以"升了几级"用全局计数 stock_ok 记录；
        //   · 每个模块要升的级数写死在 STOCK_MAX 里（工具使用含金属加工共2级、
        //     步/弓/骑护甲各2级、青铜盾1级）；
        //   · 每座仓库各自记"当前升哪个模块 + 在等哪条指令的返回码"，
        //     仓库空闲就从它的模块位置往下找"没升满、也没别的仓库在升"的模块发一条升级令；
        //   · 读到返回码：成功 -> 该模块级数 +1；不管成功失败都换下一个模块，循环重试；
        //   · 五个模块全部达到 STOCK_MAX -> stock_advance = 1（之后才主动进攻）。
        static const int STOCK_ACT[5] = {
            BUILDING_STOCK_UPGRADE_USETOOL,                  // 工具使用 -> 金属加工
            BUILDING_STOCK_UPGRADE_DEFENSE_INFANTRY,         // 步兵护甲 -> 鳞甲
            BUILDING_STOCK_UPGRADE_DEFENSE_ARCHER,           // 弓兵护甲 -> 鳞甲
            BUILDING_STOCK_UPGRADE_DEFENSE_RIDER,            // 骑兵护甲 -> 鳞甲
            BUILDING_STOCK_UPGRADE_MISSILE_DEFENSE_INFANTRY  // 青铜盾
        };
        static const int STOCK_MAX[5] = {2, 2, 2, 2, 1};
        static int  stock_ok[5]   = {0, 0, 0, 0, 0};         // 每个模块已成功升了几级
        static bool stock_busy[5] = {false, false, false, false, false};  // 有没有仓库正在升它
        static std::map<int,int> stock_mod;    // 仓库 SN -> 它在升/在等的模块
        static std::map<int,int> stock_ins;    // 仓库 SN -> 在等返回码的指令 id（-1 = 空闲）
        for (tagBuilding& building : info.buildings){
            if (building.Type != BUILDING_STOCK) continue;
            if (building.Percent < 100) continue;                 // 没建完的仓库不能研发
            int sn = building.SN;
            if (!stock_mod.count(sn)) stock_mod[sn] = 0;          // 新仓库从第一个模块开始找
            if (!stock_ins.count(sn)) stock_ins[sn] = -1;
            int& mod = stock_mod[sn];
            int& ins = stock_ins[sn];

            // 1) 上一条指令有返回码了 -> 记账并换下一个模块
            if (ins >= 0){
                if (!info.ins_ret.count(ins)) continue;           // 结果还没回来，本帧不动它
                int ret = info.ins_ret[ins];
                ins = -1;
                stock_busy[mod] = false;
                if (ret == ACTION_SUCCESS) stock_ok[mod]++;       // 只认成功，级数才 +1
                mod = (mod + 1) % 5;
            }
            // 2) 空闲 -> 找一个"没升满、没别人在升"的模块发升级令
            bool idle = (building.ProjectPercent <= 0 || building.ProjectPercent >= 100);
            if (idle){
                for (int k = 0; k < 5; k++){
                    int m = (mod + k) % 5;
                    if (stock_ok[m] >= STOCK_MAX[m]) continue;    // 这个模块升满了
                    if (stock_busy[m]) continue;                  // 别的仓库正在升它
                    mod = m;
                    ins = ai.BuildingAction(sn, STOCK_ACT[m]);
                    stock_busy[m] = true;
                    break;
                }
            }
        }
        // 3) 五个模块都升满 -> 允许进攻
        if (!stock_advance){
            int count = 0;
            for (int i = 0; i < 5; i++){
                if (stock_ok[i] >= STOCK_MAX[i]){count++;}
            }
            if (count >= 2){
                stock_advance = 1;
                attack_log(LOG_STOCK, "仓库科技达标，转入主动进攻阶段");
            }
        }
    }
}

// ===== 波次判断 =====
// 敌人三波是"按帧数到点"发动的，时间点与 enemyai 里的 FAT/SAT/TAT 一致：
// 第 1 波 6000 帧、第 2 波 13500 帧、第 3 波 21000 帧（1 帧 = TimePerFrame 毫秒）。
// 只看"视野里出现第三波专属兵种"会把波次判断提前：探路弓箭手会一路摸到敌方基地，
// 那里本来就站着投石车/四马战车/骑兵守军，看到它们并不代表第三波已经压过来。
// 所以这里把"帧数"和"敌军检测"结合起来：
//   帧数给时间窗口 —— 波次只能按时间往前走，视野不会让波次提前；
//   视野给交战证据 —— 只回答"这一波还在不在打"，连续 EMPTY_CONFIRM_MS 看不到敌军才算这波结束。
static const int WAVE_ARRIVE_FRAME[3] = {6000, 13500, 21000};   // 三波到点帧数
static const int WAVE_WAIT_MS = 20000;                          // 第三波到点后留给它到齐/推进/交战的时间
static const int EMPTY_CONFIRM_MS = 3000;                       // 视野连续空这么久才算这波打完
static int wave_now = 0;                                        // 当前波次：0=开局，1/2/3=第几波

// 敌军是否已经压到我们这一侧（离我方市镇中心比离敌方角落更近）。
// 用来过滤"蹲在敌方基地里的守军"：探路兵在对面看到守军，不算第三波还在打我们。
static bool enemy_in_our_half(const tagArmy& e){
    const double d_our_side   = find_distance(center_x, center_y, e.BlockDR, e.BlockUR);
    const double d_enemy_side = find_distance(safe(MAP_L - 1 - center_x),
                                              safe(MAP_U - 1 - center_y),
                                              e.BlockDR, e.BlockUR);
    return d_our_side <= d_enemy_side;
}

void detect_wave(){
    // ① 帧数：按时间现在最多到第几波（时间只会前进，不回退）
    int wave_by_frame = 0;
    if (info.GameFrame >= WAVE_ARRIVE_FRAME[2])      wave_by_frame = 3;
    else if (info.GameFrame >= WAVE_ARRIVE_FRAME[1]) wave_by_frame = 2;
    else if (info.GameFrame >= WAVE_ARRIVE_FRAME[0]) wave_by_frame = 1;

    if (wave_by_frame > wave_now){
        wave_now = wave_by_frame;
        ai.DebugText("波次判断：进入第 " + QString::number(wave_now) + " 波（帧 " +
                     QString::number(info.GameFrame) + "）");
    }

    // ② 敌军检测：只记帧号，不用它推进波次
    //    只认"压到我们这半场"的敌军，蹲在敌方基地的守军不算在打
    bool enemy_pressing_us = false;
    for (const tagArmy& e : info.enemy_armies){
        if (enemy_in_our_half(e)){ enemy_pressing_us = true; break; }
    }
    static int enemy_seen_frame = -1;        // 最近一次敌军压到我们这半场的帧
    static int wave3_contact_frame = -1;     // 第三波窗口里第一次被压过来的帧
    if (enemy_pressing_us){
        enemy_seen_frame = info.GameFrame;
        if (wave_now >= 3 && wave3_contact_frame < 0) wave3_contact_frame = info.GameFrame;
    }

    if (wave_now < 3) return;

    // ③ 第三波是否打完：时间 + 视野一起判断
    //    计时起点用"第三波窗口里第一次接敌"；一直没接敌就用第三波到点兜底，避免卡死。
    const int base_frame = (wave3_contact_frame >= 0) ? wave3_contact_frame : WAVE_ARRIVE_FRAME[2];
    const int last_seen = (enemy_seen_frame > base_frame) ? enemy_seen_frame : base_frame;
    const long long engaged_ms = 1LL * (info.GameFrame - base_frame) * TimePerFrame;
    const long long empty_ms   = 1LL * (info.GameFrame - last_seen) * TimePerFrame;

    // enemy_armies 只包含当前可见的敌军；短暂离开视野不能算打败。
    if (engaged_ms >= WAVE_WAIT_MS && empty_ms >= EMPTY_CONFIRM_MS){
        ai.DebugText("第三波结束，进入第三阶段");
        now_stage = STAGE_THIRD;
    }
}

void attack(){
    tagArmy* priest = nullptr;
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_PRIEST){
            priest = &army;
            priest_SN = army.SN;
            break;
        }
    }
    tagArmy* leader = nullptr;
    static int scout_sn = -1;
    for (tagArmy& army : info.armies){
        if (army.SN == scout_sn){
            leader = &army;
            break;
        }
    }
    if (leader == nullptr){
        const int LEADER_SORT[7] = {AT_COMPOSITE_BOWMAN, AT_CHARIOT_ARCHER, AT_IMPROVED,
                                    AT_BOWMAN, AT_CAVALRY, AT_CHARIOT, AT_SCOUT};
        for (int i = 0; i < 7 && leader == nullptr; i++){
            for (tagArmy& army : info.armies){
                if (army.Sort == LEADER_SORT[i]){
                    leader = &army;
                    scout_sn = army.SN;
                    break;
                }
            }
        }
    }
    if (leader == nullptr) leader = priest;

    // 每帧先锁一次最终目标（看到敌方武器场就锁它，之后不再改）：
    // 后面集结点、探针、推进、祭司转化都用同一套 scout_dd。
    if (leader != nullptr) scout_lock(*leader);

    // aim 换成武器场之后，集结点必须跟着重新基准一次：
    // 集结点 = 最终 aim（武器场）往我方市镇中心方向退 RALLY_BACKOFF 格。
    // 之后仍旧只允许"清空兵线 +1 格"地前移，不会来回改。
    if (scout_dd_x >= 0 && (rally_target_x != scout_dd_x || rally_target_y != scout_dd_y)){
        rally_x = -1;
        rally_y = -1;
        if (choose_rally_point()){
            rally_advance_frame = -1;
            probe_line_clear = false;       // 换了目标/集结线：兵线是否清空要重新由探针确认
            // 注意：这里**不再清空突击者**（原来会把 skirmisher_sn/done/retreating 全重置）。
            // 只要锁到的目标还在动（比如锁的是敌方部队，它每挪一格都会走到这儿），一重置就会
            // "下一帧重新选突击者 -> 它正在交战 -> 当帧判已退回原位"，日志里那串三连就是这么来的。
            attack_log_now("最终目标换成武器场：集结点重新基准，全队改到新集结线");
        }
    }

    static int aim_x = -1, aim_y = -1;
    if (aim_x < 0){
        aim_x = (center_x < 50) ? (MAP_L - 1) : 0;
        aim_y = (center_y < 50) ? (MAP_U - 1) : 0;
    }

    bool rally_waiting = false;
    // 人口到 50（attack() 才会被调）就先往"预备集结区"集合，不再等仓库科技——
    // 这样兵在家门口就攒好，省掉"先跑出去再被拉回来"的运输时间。
    if ((int)info.armies.size() >= ASSAULT_MIN_ARMY && last_enemy_contact_x >= 0){
        rally_waiting = !gather_open_loop() && !assault_started;
    }

    const double ATTACK_R = 12.0;
    auto near_party = [&](int x, int y)->bool{
        // 以"全队任何一个人"为准，不再只看队长——队长(突击者)出去探路时，
        // 只看队长会连"敌人已经贴到队伍身上"都不算接敌，于是只会一直后撤。
        for (const tagArmy& army : info.armies){
            if (army.Blood <= 0) continue;
            if (find_distance(army.BlockDR, army.BlockUR, x, y) <= ATTACK_R) return true;
        }
        return false;
    };
    bool in_battle = false;
    for (const tagArmy& enemy : info.enemy_armies){
        if (near_party(enemy.BlockDR, enemy.BlockUR)){
            in_battle = true;
            break;
        }
    }

    // 队形判定：进攻要等"人差不多齐、位置差不多"。没齐就先把人收拢，
    // 不能让落单的人自己往敌人跟前凑——那是一个一个送人头。
    int form_x = -1, form_y = -1;
    bool gathered_now = army_gathered(leader, form_x, form_y);

    // 祭司也是队伍的一员：它掉得太远就等它一下。血多血少都跟着走，不回城。
    if (gathered_now && priest != nullptr && leader != nullptr && leader != priest &&
        priest->Blood > 0 &&
        find_distance(priest->BlockDR, priest->BlockUR,
                      leader->BlockDR, leader->BlockUR) > COHESION_R + 12.0){
        gathered_now = false;
    }

    bool gathered = gathered_now;
    if (gathered_now){
        regroup_begin_frame = -1;
        regroup_giveup = false;
    }else if (!regroup_giveup){
        if (regroup_begin_frame < 0){
            regroup_begin_frame = info.GameFrame;
        }else if ((info.GameFrame - regroup_begin_frame) * TimePerFrame > REGROUP_WAIT_MS){
            attack_log_now("等队形超时，按现状推进");   // 兜底：有人实在靠不过来，不能干等
            regroup_giveup = true;
            gathered = true;
        }
    }else{
        gathered = true;      // 已经放弃等待，直到真的聚齐再恢复
    }

    // 看到敌方来兵（视野里靠近队长 BAIT_SIGHT_R 内）——不管队形齐不齐、有没有挨打，
    // 这就是"来兵了"，该后撤骗兵。
    const bool enemy_incoming = enemy_approaching(leader, BAIT_SIGHT_R);
    // 只剩敌建筑（没有活着的敌兵）：不后撤、不勾引，走下面的"猛推拆家"分支。
    const bool only_buildings = only_enemy_buildings_left();

    // ===== 兵线：这一条线没清空之前，集结点不变、也不往前压 =====
    if (enemy_incoming){
        enemy_line_clear_frame = -1;
        if (!enemy_line_alive){
            enemy_line_alive = true;
            probe_line_clear = false;      // 又看到兵线：探针那条"已清空"的结论作废
            enemy_wave_cleared = false;    // 来了新兵线：之前"清空过"的结论作废
            attack_log_now("兵线出现：集结点保持不变，先把敌人骗到集结区再打");
        }
    }else if (enemy_line_alive){
        if (enemy_line_clear_frame < 0){
            enemy_line_clear_frame = info.GameFrame;
        }else if ((info.GameFrame - enemy_line_clear_frame) * TimePerFrame >= LINE_CLEAR_MS){
            enemy_line_alive = false;
            enemy_wave_cleared = true;     // 这一波确实打空了
            enemy_line_clear_frame = -1;
            rally_advance_frame = -1;          // 清空后重新计时，再把集结点往前挪
            skirmisher_sn = -1;                // 探针重新待命：下一波照样骗到集结区
            skirmisher_done = false;
            skirmisher_retreating = false;
            attack_log_now("兵线清空：探针重新待命，准备把集结点往前挪一点");
        }
    }

    // 兵线清空后的"集结区前进"改成开环：由下面的进攻状态机统一处理（要求 3）。

    // 集结等太久（很可能路被堵住、或者集结点在河对岸）：放弃原地集结，按现状推进，别死等。
    if (rally_waiting){
        if (rally_begin_frame < 0){
            rally_begin_frame = info.GameFrame;
        }else if ((info.GameFrame - rally_begin_frame) * TimePerFrame > RALLY_WAIT_MS){
            rally_waiting = false;
            assault_started = true;
            attack_log_now("集结超时（地形/拥堵卡住）：放弃原地集结，按现有位置推进");
        }
    }else{
        rally_begin_frame = -1;      // 不在集结就清掉计时
    }

    // ===== 进攻状态机（要求 2/3：后撤、集结区前进都开环）=====
    // 状态判定 + 集结区前进放在 run_skirmisher 之前：探针在外面（run_skirmisher 返回 true）时，
    // 集结点也要照常一格一格前移，不能被那句提前 return 吞掉。
    if (!assault_started){
        attack_phase = AP_GATHER;
    }else if (attack_phase == AP_GATHER || attack_phase == AP_SEEK){
        attack_phase = AP_ADVANCE;                  // 刚集结完 -> 进入开环推进
    }
    if (!enemy_incoming) retreat_latched = false;   // 敌情消失，这一波后撤解除
    if (attack_phase == AP_FIGHT && !in_battle && !enemy_incoming){
        attack_phase = AP_ADVANCE;                  // 打完/敌人走了 -> 继续推进
    }

    // ② 集结区前进（开环）：挪一格集结点 -> 全队各走自己的落点。
    // 这里不 return：后面的 run_skirmisher 还要照常驱动探针，别把它一起吞掉。
    if (assault_started && attack_phase == AP_ADVANCE &&
        !enemy_line_alive && !enemy_incoming && army_massed() &&
        leader != nullptr && rally_x >= 0 &&
        army_in_position(rally_x, rally_y, true)){
        if (rally_advance_frame < 0){
            rally_advance_frame = info.GameFrame;                   // 先等一个间隔，确认真的清空了
        }else if ((info.GameFrame - rally_advance_frame) * TimePerFrame >= RALLY_ADVANCE_MS){
            rally_advance_frame = info.GameFrame;
            advance_rally_point();                                  // 集结点往敌营方向挪一格（带地形筛选）
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_PRIEST) continue;
                if (army.Sort == AT_STONE_THROWER) continue;
                const Point g = unit_goal(army.SN, rally_x, rally_y);
                open_loop_move_to(army, g.x, g.y, false);           // 各走各的落点
            }
            siege_keep_rear(leader, rally_x, rally_y);
            attack_log(LOG_RALLY, "集结区前进(开环): 集结点 " + QString::number(rally_x) + "," +
                       QString::number(rally_y));
        }
    }

    if (rally_waiting) return;
    if (assault_started && run_skirmisher(leader)) return;

    // 队形：齐没齐（内容不变不重复打，限速防抖）
    attack_log(LOG_FORM, gathered ? QString("队形齐了，进入推进/统一攻击")
                                  : QString("队形没齐，先收拢等人"));
    // 接敌：只在状态翻转时打一条
    static bool logged_battle = false;
    if (in_battle != logged_battle){
        logged_battle = in_battle;
        attack_log_now(in_battle ? QString("接敌：敌军进入队长 12 格范围")
                                 : QString("脱离接敌范围"));
    }

    // 能打的前提：敌人已经贴上来（队长 12 格内）而且我们人齐了。
    // 用 army_massed()（只看大部队在不在重心附近）而不是 gathered：
    // gathered 会因为"队长(=突击者)出去探路"变 false，导致贴到脸上也不开打。
    const bool can_fight = (in_battle && army_massed());
    // 看到敌方来兵、但眼下打不了（没贴上或没齐）就立刻后撤——不管队形齐没齐、
    // 有没有挨打、挂在哪个阶段。把敌人从营地里引到集结区，再统一打。
    // 只在"真的在挨打"且打不了时才全队后撤——光看到兵不撤，否则连开打的机会都没有。
    const bool bait_retreat = (assault_started && !can_fight && enemy_incoming && army_under_attack());
    static bool logged_bait = false;
    if (bait_retreat != logged_bait){
        logged_bait = bait_retreat;
        attack_log_now(bait_retreat
            ? QString("看到敌方来兵：立刻后撤到集结区，不恋战") +
              (army_under_attack() ? QString("（已在挨打）") : QString(""))
            : QString("骗兵结束，恢复推进/开打"));
    }

    // 状态判定 + 集结区前进已上移到 run_skirmisher 之前（见上）。
    // ① 后撤（开环）：进入时全队各发一条后退命令，之后只等到位；到位且 idle 就直接进攻。
    const bool enter_retreat = bait_retreat && !retreat_latched && !only_buildings &&
        (attack_phase == AP_ADVANCE || attack_phase == AP_GATHER || attack_phase == AP_SEEK);
    if (enter_retreat){
        int rx, ry;
        if (choose_retreat_point(form_x, form_y, rx, ry)){
            retreat_x = rx; retreat_y = ry;
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_PRIEST) continue;
                if (army.Sort == AT_STONE_THROWER) continue;
                const Point g = unit_goal(army.SN, retreat_x, retreat_y);
                open_loop_move_to(army, g.x, g.y, false);               // 各退各的落点
            }
            siege_keep_rear(leader, retreat_x, retreat_y);
            retreat_arrive_r = -1.0;                                    // 骗兵后撤：到位半径用 COHESION_R
            retreat_begin_frame = info.GameFrame;
            attack_phase = AP_RETREAT;
            retreat_latched = true;
            attack_log_now("后撤(开环): 退往 " + QString::number(retreat_x) + "," +
                           QString::number(retreat_y));
        }
    }

    // ①-2 勾引（近战诱敌）：前进/接敌后，看到兵线且有人受伤 -> 近战兵后撤 LURE_RETREAT_STEP 格诱敌，
    //      远程兵种原地一直进攻（远程后退丢输出；近战退才能把敌人钓出来）。
    const bool lure_ready = (info.GameFrame - lure_frame) * TimePerFrame >= LURE_COOLDOWN_MS;
    const bool enter_lure = !enter_retreat && !only_buildings && assault_started && enemy_line_alive &&
        (attack_phase == AP_ADVANCE || attack_phase == AP_FIGHT) &&
        lure_ready && someone_hurt_recently();
    if (enter_lure){
        int ex = -1, ey = -1;
        nearest_visible_enemy(leader, ex, ey);
        // 先数活着的近战（不含祭司），只派其中约 LURE_MELEE_RATIO（四分之三）去勾引
        int melee_n = 0;
        for (const tagArmy& army : info.armies){
            if (army.Blood <= 0) continue;
            if (army.Sort == AT_PRIEST) continue;
            if (!is_melee_sort(army.Sort)) continue;
            melee_n++;
        }
        int want = int(melee_n * LURE_MELEE_RATIO + 0.999);     // 向上取整
        if (want < 1) want = 1;
        if (want > melee_n) want = melee_n;
        // 挑"离敌人最近"的前 want 个近战当诱饵（剩下的近战留在原地进攻）
        std::vector<int> picked;
        for (int k = 0; k < want; k++){
            int best = -1; double best_d = 1e18;
            for (const tagArmy& army : info.armies){
                if (army.Blood <= 0) continue;
                if (army.Sort == AT_PRIEST) continue;
                if (!is_melee_sort(army.Sort)) continue;
                bool dup = false;
                for (size_t j = 0; j < picked.size(); j++) if (picked[j] == army.SN){ dup = true; break; }
                if (dup) continue;
                const double d = (ex >= 0)
                    ? find_distance(army.BlockDR, army.BlockUR, ex, ey)
                    : find_distance(army.BlockDR, army.BlockUR, center_x, center_y);
                if (best < 0 || d < best_d){ best = army.SN; best_d = d; }
            }
            if (best < 0) break;
            picked.push_back(best);
        }
        int sent = 0;
        for (size_t k = 0; k < picked.size(); k++){
            for (tagArmy& army : info.armies){
                if (army.SN != picked[k] || army.Blood <= 0) continue;
                // 退点：从自己位置朝"背离最近敌人"方向退 LURE_RETREAT_STEP 格
                double bx, by;
                if (ex >= 0){ bx = double(army.BlockDR - ex); by = double(army.BlockUR - ey); }
                else        { bx = double(center_x - army.BlockDR); by = double(center_y - army.BlockUR); }
                double len = sqrt(bx * bx + by * by);
                if (len < 0.001){ bx = 1.0; by = 0.0; len = 1.0; }
                const int rx = safe(army.BlockDR + int(bx / len * LURE_RETREAT_STEP + (bx >= 0 ? 0.5 : -0.5)));
                const int ry = safe(army.BlockUR + int(by / len * LURE_RETREAT_STEP + (by >= 0 ? 0.5 : -0.5)));
                int sx = rx, sy = ry;
                if (!find_standable(rx, ry, sx, sy, 0, 6)){ sx = rx; sy = ry; }
                open_loop_move_to(army, sx, sy, false);     // 只有这 3/4 近战退，其余不动
                sent++;
                break;
            }
        }
        if (sent > 0){
            lure_frame = info.GameFrame;
            attack_log_now("勾引(近战3/4)：派 " + QString::number(sent) + "/" + QString::number(melee_n) +
                           " 个近战后撤 " + QString::number(LURE_RETREAT_STEP) + " 格诱敌，其余继续进攻");
        }
    }

    if (only_buildings && attack_phase == AP_RETREAT) attack_phase = AP_ADVANCE;  // 只剩建筑：不再退
    if (attack_phase == AP_RETREAT){
        siege_keep_rear(leader, retreat_x, retreat_y);
        // 一回到 idle（且大致退到位）就转进攻；最多退 RETREAT_MAX_MS，到点不管到没到位都强制转，
        // 否则战斗中兵一直打架（不是 idle）会永远出不去，卡在后撤里不打也不走。
        const int max_frames = RETREAT_MAX_MS / (TimePerFrame > 0 ? TimePerFrame : 1);
        const bool timeout = (info.GameFrame - retreat_begin_frame) >= max_frames;
        if (timeout || army_in_position(retreat_x, retreat_y, true, retreat_arrive_r)){
            int ex = -1, ey = -1;
            const int near_sn = nearest_visible_enemy(leader, ex, ey);
            if (near_sn >= 0){
                for (tagArmy& army : info.armies){
                    if (army.Sort == AT_PRIEST) continue;
                    if (army.Sort == AT_STONE_THROWER) continue;
                    ai.HumanAction(army.SN, near_sn);               // 直接进攻就近可见敌人
                }
                attack_log_now("后撤到位：直接进攻就近可见敌人 SN=" + QString::number(near_sn));
                attack_phase = AP_FIGHT;
            }else{
                attack_phase = AP_ADVANCE;                          // 视野里没人可打：恢复推进
            }
        }else{
            return;                                                 // 还在后撤路上：等开环命令跑完
        }
    }

    // ② 集结区前进已上移到 run_skirmisher 之前（探针在外面时集结点也要照常前移）。

    if (can_fight){
        static int focus_sn = -1;
        bool focus_ok = false;
        for (const tagArmy& enemy : info.enemy_armies){
            if (enemy.SN == focus_sn && near_party(enemy.BlockDR, enemy.BlockUR)){
                focus_ok = true;
                break;
            }
        }
        if (!focus_ok){
            focus_sn = -1;
            double best_score = 0;
            int from_x = leader ? leader->BlockDR : center_x;
            int from_y = leader ? leader->BlockUR : center_y;
            for (const tagArmy& enemy : info.enemy_armies){
                if (!near_party(enemy.BlockDR, enemy.BlockUR)) continue;
                double score = -find_distance(from_x, from_y, enemy.BlockDR, enemy.BlockUR);
                if (enemy.WorkObjectSN == priest_SN) score += 200;
                if (is_enemy_ranged(enemy))          score += 50;
                if (focus_sn == -1 || score > best_score){
                    focus_sn = enemy.SN;
                    best_score = score;
                }
            }
        }
        if (focus_sn != -1){
            QString fname = QString("未知");
            for (const tagArmy& en : info.enemy_armies){
                if (en.SN == focus_sn){ fname = soldier_name(en.Sort); break; }
            }
            attack_log(LOG_FOCUS, "统一集火: SN=" + QString::number(focus_sn) + "（" + fname + "）");
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_PRIEST) continue;      // 祭司走转化那条线，不参与围殴
                if (army.NowState != HUMAN_STATE_IDLE) continue;
                // 统一攻击：大家打同一个目标；只有离队形太远、还没跟上的个别兵先去归队
                if (form_x >= 0 &&
                    find_distance(army.BlockDR, army.BlockUR, form_x, form_y) > COHESION_R * 2.0) continue;
                ai.HumanAction(army.SN, focus_sn);
            }
        }
    }

    if (in_battle && gathered) focus_enemy_siege(leader);

    // 兵线清空后：先安排近战兵去武器场边上的敌箭塔下扛伤，祭司再进去转化。
    // 这一步放在祭司走位之前，祭司才能知道"塔有没有人扛住"。
    tank_enemy_towers_for_priest(priest);

    // 祭司保命优先：挨打 / 兵线贴脸 -> 立刻往回撤，不管它在转化、治疗还是走路。
    // 撤的时候本帧就不让它转化/治疗/跟队了。
    priest_fleeing = priest_survive_step(priest);

    // 祭司血量低于 PRIEST_LOW_HP_PCT：不主动往前跟（只待在"队伍最后方"），但**转化照常**——
    // 转化时由引擎带它走，不受这条限制。
    const bool priest_low_hp = (priest != nullptr && priest->Blood > 0 && priest->MaxBlood > 0 &&
                                priest->Blood * 100 < priest->MaxBlood * PRIEST_LOW_HP_PCT);

    if (priest && leader && leader != priest){
        attack_log(LOG_PRIEST_MODE, "祭司跟随队长，优先转化投石车");
        if (!priest_fleeing && priest->NowState == HUMAN_STATE_IDLE){
            int convert_target = -1;
            double best_score = 0;
            if (priest->ConvertCooldown <= 0){
                // ① 最高优先：敌方武器场（本局胜利条件就是把它转化过来）
                //    条件由 yard_convert_ready() 把关：发现武器场 + 没兵线 + 边上箭塔都被近战占住
                //    （塔被拆光了也算"占住"）。距离不用自己算——引擎会带着祭司走过去，
                //    转化建筑本来就要贴到建筑边上（见 Core_CondiFunc 里祭司转化建筑的 disAttack）。
                const int yard_sn = enemy_siege_yard();
                if (yard_sn >= 0 && yard_convert_ready(priest)){
                    convert_target = yard_sn;
                    attack_log(LOG_PRIEST_CONVERT, "祭司转化敌方武器场: SN=" + QString::number(yard_sn));
                }else if (yard_sn >= 0){
                    attack_log(LOG_YARD_WAIT, "看到武器场，但兵线没清空/箭塔还没被占住：暂不转化");
                }
                if (convert_target == -1){
                    for (const tagArmy& enemy : info.enemy_armies){
                        if (enemy.Blood <= 0) continue;
                        double dis = find_distance(priest->BlockDR, priest->BlockUR, enemy.BlockDR, enemy.BlockUR);
                        // 投石车最优先：稍超出射程也先往它那边压，由引擎的"移动->转化"走进射程
                        const bool siege = (enemy.Sort == AT_STONE_THROWER);
                        const double reach = siege ? double(DIS_PRIEST) + 4.0 : double(DIS_PRIEST);
                        if (dis > reach) continue;
                        double score = -dis;
                        if (siege)                            score += 10000.0;   // 优先转化对方投石车
                        if (enemy.Sort == AT_PRIEST)          score += 500.0;      // 其次是对方的祭司
                        if (enemy.WorkObjectSN == priest->SN) score += 100;
                        if (is_enemy_ranged(enemy))           score += 30;
                        if (convert_target == -1 || score > best_score){
                            convert_target = enemy.SN;
                            best_score = score;
                        }
                    }
                }
            }
            if (convert_target != -1){
                QString cname = QString("未知");
                for (const tagArmy& en : info.enemy_armies){
                    if (en.SN == convert_target){ cname = soldier_name(en.Sort); break; }
                }
                attack_log(LOG_PRIEST_CONVERT, "祭司转化: SN=" + QString::number(convert_target) +
                           "（" + cname + "）");
                ai.HumanAction(priest->SN, convert_target);
            }else if (priest_low_hp){
                // 低血：不跟着队长往前，退到"队伍最后方"待着；转化照常（上面那条分支）。
                int rx = -1, ry = -1;
                if (priest_rear_point(priest, rx, ry) &&
                    find_distance(priest->BlockDR, priest->BlockUR, rx, ry) > 2.5){
                    ai.HumanMove(priest->SN, (rx + 0.5) * BLOCKSIDELENGTH,
                                 (ry + 0.5) * BLOCKSIDELENGTH);
                }
            }else{
                double bx = 1.0, by = 0.0;
                int fx = -1, fy = -1;
                double fbest = 0;
                for (const tagArmy& enemy : info.enemy_armies){
                    double d = find_distance(leader->BlockDR, leader->BlockUR, enemy.BlockDR, enemy.BlockUR);
                    if (fx < 0 || d < fbest){
                        fx = enemy.BlockDR;
                        fy = enemy.BlockUR;
                        fbest = d;
                    }
                }
                if (fx >= 0){ bx = leader->BlockDR - fx; by = leader->BlockUR - fy; }
                else        { bx = leader->BlockDR - aim_x; by = leader->BlockUR - aim_y; }
                double blen = sqrt(bx * bx + by * by);
                if (blen < 0.001){ bx = 1.0; by = 0.0; blen = 1.0; }
                const int REAR = 5;      // 平时吊在队长后面 5 格
                int hx = safe(leader->BlockDR + int(bx / blen * REAR + (bx >= 0 ? 0.5 : -0.5)));
                int hy = safe(leader->BlockUR + int(by / blen * REAR + (by >= 0 ? 0.5 : -0.5)));
                // 落点别扎进敌人堆里：离最近敌人太近就再往外推 6 格（"远一点的地方"）
                {
                    int nex = -1, ney = -1; double ned = 1e18;
                    if (nearest_enemy_xy(hx, hy, nex, ney, ned) && ned < PRIEST_FLEE_R + 3.0){
                        double ddx = double(hx - nex), ddy = double(hy - ney);
                        double dl = sqrt(ddx * ddx + ddy * ddy);
                        if (dl < 0.001){
                            ddx = double(hx - leader->BlockDR); ddy = double(hy - leader->BlockUR);
                            dl = sqrt(ddx * ddx + ddy * ddy);
                        }
                        if (dl < 0.001){ ddx = 1.0; ddy = 0.0; dl = 1.0; }
                        hx = safe(hx + int(ddx / dl * 6.0 + (ddx >= 0 ? 0.5 : -0.5)));
                        hy = safe(hy + int(ddy / dl * 6.0 + (ddy >= 0 ? 0.5 : -0.5)));
                    }
                }
                if (!can_pass(hx, hy)){                    // 那格不能站就找旁边的空地
                    bool found = false;
                    for (int r = 1; r <= 4 && !found; r++){
                        for (int dx = -r; dx <= r && !found; dx++){
                            for (int dy = -r; dy <= r; dy++){
                                if (abs(dx) != r && abs(dy) != r) continue;
                                int tx = safe(hx + dx), ty = safe(hy + dy);
                                if (can_pass(tx, ty)){ hx = tx; hy = ty; found = true; break; }
                            }
                        }
                    }
                }
                if (find_distance(priest->BlockDR, priest->BlockUR, hx, hy) > 3){
                    ai.HumanMove(priest->SN, (hx + 0.5) * 35.5, (hy + 0.5) * 35.5);
                }else{
                    // 只有敌人真的贴到祭司身上（10 格内）才不治；前线在打的时候照样奶
                    bool foe_near = false;
                    for (const tagArmy& enemy : info.enemy_armies){
                        if (find_distance(priest->BlockDR, priest->BlockUR, enemy.BlockDR, enemy.BlockUR) <= 10.0){
                            foe_near = true;
                            break;
                        }
                    }
                    if (!foe_near){
                        int heal_target = -1;
                        double heal_score = 0;
                        for (tagArmy& army : info.armies){
                            if (army.Sort == AT_PRIEST) continue;
                            if (army.NowState != HUMAN_STATE_IDLE) continue;
                            if (army.Blood >= army.MaxBlood) continue;
                            double dis = find_distance(priest->BlockDR, priest->BlockUR, army.BlockDR, army.BlockUR);
                            if (dis > double(DIS_PRIEST)) continue;
                            double miss = 1.0 - double(army.Blood) / double(army.MaxBlood);
                            double score = miss * 10.0 - dis;         // 越残、越近越优先
                            if (heal_target == -1 || score > heal_score){
                                heal_target = army.SN;
                                heal_score = score;
                            }
                        }
                        if (heal_target != -1){
                            for (const tagArmy& h : info.armies){
                                if (h.SN != heal_target) continue;
                                attack_log(LOG_PRIEST_HEAL, "祭司治疗: SN=" + QString::number(heal_target) +
                                           "（" + soldier_name(h.Sort) + "，残血 " +
                                           QString::number(int(100 - h.Blood * 100 / (h.MaxBlood > 0 ? h.MaxBlood : 1))) +
                                           "%）");
                                break;
                            }
                            ai.HumanAction(priest->SN, heal_target);
                        }
                    }
                }
            }
        }
    }else if (!priest_fleeing){
        attack_log(LOG_PRIEST_MODE, "祭司没有队长可跟，回撤守塔/回市镇中心");
        priest_guard();      // 血少 / 没有队长 -> 回家、躲塔、脱战回血那套
    }

    if (!priest_fleeing) priest_priority_convert(priest);
    maintain_priest_guard(priest, leader);

    // ===== 保卫祭司：祭司挨打了 -> 全队先把这个打他的人秒了（放最后，覆盖其它集火）=====
    if (assault_started && priest != nullptr && priest->Blood > 0 &&
        (info.GameFrame - priest_hurt_frame) * TimePerFrame <= PRIEST_GUARD_HURT_MS){
        const int avenger_sn = priest_attacker(priest);
        if (avenger_sn >= 0){
            static int logged_avenger = -1;
            if (logged_avenger != avenger_sn){
                logged_avenger = avenger_sn;
                attack_log_now("保卫祭司：祭司挨打，全队优先秒 SN=" + QString::number(avenger_sn));
            }
            for (tagArmy& army : info.armies){
                if (army.Blood <= 0) continue;
                if (army.Sort == AT_PRIEST) continue;
                ai.HumanAction(army.SN, avenger_sn);
            }
            return;     // 这一帧就干这件事（护卫祭司优先级最高）
        }
    }

    // 后撤已由上面的进攻状态机（开环）统一处理；
    // 这里只保留"敌人磨磨蹭蹭不肯进来就把探针重新放出去撩一下"的逻辑（大部队仍守集结线）。
    if (bait_retreat && skirmisher_done){
        skirmisher_sn = -1;
        skirmisher_done = false;
        skirmisher_retreating = false;
        attack_log_now("敌人不进来：重新派探针去撩");
    }

    if (can_fight) pinpoint_enemy_siege(leader);

    // 打起来了也别让掉队的站着不动：把没跟上队形的人往锚点收（不打断正在动手的）。
    // 不再依赖 gathered——队形就算齐了，新造出来的兵也得自己跟上，否则会一直杵在出生点。
    if (form_x >= 0 && form_y >= 0){
        for (tagArmy& army : info.armies){
            if (army.Blood <= 0) continue;
            if (army.Sort == AT_PRIEST || army.Sort == AT_STONE_THROWER) continue;
            if (army.NowState != HUMAN_STATE_IDLE) continue;          // 正在动手的不打断
            if (find_distance(army.BlockDR, army.BlockUR, form_x, form_y) <= COHESION_R) continue;
            const Point g = unit_goal(army.SN, form_x, form_y);
            open_loop_move_to(army, g.x, g.y, false);                 // 各补各的落点，跟上大部队
        }
    }

    if (in_battle) return;     // 打起来了就只打仗，不再走拆家/护卫/探路

    // ===== 只剩敌建筑：猛推硬拆（和后撤/勾引分开）=====
    // 没有活着的敌兵、只差建筑时：立刻把兵力摊开，同时打各座箭塔（箭塔优先，其余建筑其次），
    // 扛着塔的伤害硬打；武器场除外（留给祭司直接转化）。
    if (assault_started && only_buildings){
        std::vector<int> tgts;
        for (const tagBuilding& b : info.enemy_buildings){
            if (b.Type == BUILDING_ARROWTOWER) tgts.push_back(b.SN);   // 箭塔优先
        }
        for (const tagBuilding& b : info.enemy_buildings){
            if (b.Type == BUILDING_SIEGE || b.Type == BUILDING_ARROWTOWER) continue;
            tgts.push_back(b.SN);                                       // 其余建筑其次
        }
        if (!tgts.empty()){
            static int logged_n = -1;
            if (logged_n != (int)tgts.size()){
                logged_n = (int)tgts.size();
                attack_log_now("只剩敌建筑：分散兵力拆家，目标数=" + QString::number((int)tgts.size()));
            }
            int idx = 0;
            for (tagArmy& army : info.armies){
                if (army.Blood <= 0) continue;
                if (army.Sort == AT_PRIEST) continue;                   // 祭司继续转化/治疗
                if (army.NowState != HUMAN_STATE_IDLE) continue;        // 正在打/走的别打断
                ai.HumanAction(army.SN, tgts[idx % (int)tgts.size()]);  // 摊到各座塔/建筑上
                idx++;
            }
            return;      // 这一帧专心拆家
        }
        // 只剩武器场了：交给祭司转化，走下面的原逻辑
    }

    bool in_assault = false;
    // 拆家：只排除武器场（要留给祭司转化），其余敌建筑（含箭塔）都要清掉。
    // 注意：兵线一旦清空（wave_cleared）就不再走这条路——直接奔武器场，
    // 边上的箭塔交给近战兵扛着，祭司在后面转化（见 tank_enemy_towers_for_priest）。
    for (const tagBuilding& building : info.enemy_buildings){
        if (building.Type == BUILDING_SIEGE) continue;        // 武器场要留给祭司转化，不能拆
        if (near_party(building.BlockDR, building.BlockUR)){
            in_assault = true;
            break;
        }
    }
    if (in_assault && !wave_cleared()){
        pinpoint_enemy_siege(leader);
        static int focus_b = -1;
        bool focus_ok = false;
        for (const tagBuilding& b : info.enemy_buildings){
            if (b.Type == BUILDING_SIEGE) continue;
            if (b.SN == focus_b && near_party(b.BlockDR, b.BlockUR)){
                focus_ok = true;
                break;
            }
        }
        if (!focus_ok){
            focus_b = -1;
            double best_dis = 0;
            int from_x = leader ? leader->BlockDR : center_x;
            int from_y = leader ? leader->BlockUR : center_y;
            for (const tagBuilding& b : info.enemy_buildings){
                if (b.Type == BUILDING_SIEGE) continue;
                if (!near_party(b.BlockDR, b.BlockUR)) continue;
                double dis = find_distance(from_x, from_y, b.BlockDR, b.BlockUR);
                if (focus_b == -1 || dis < best_dis){
                    focus_b = b.SN;
                    best_dis = dis;
                }
            }
        }
        if (focus_b != -1){
            attack_log(LOG_BUILD, "拆家: 集火建筑 SN=" + QString::number(focus_b));
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_PRIEST) continue;
                if (army.NowState != HUMAN_STATE_IDLE) continue;
                // 没跟上队形的先归队，只在队形附近的人拆家
                if (form_x >= 0 &&
                    find_distance(army.BlockDR, army.BlockUR, form_x, form_y) > COHESION_R * 2.0) continue;
                ai.HumanAction(army.SN, focus_b);   // 队形附近的人打同一个建筑
            }
        }
        return;
    }

    if (leader){
        // 目标：看到敌情就锁定（和 find_enemy 共用一套锁定变量），先地图中心、再敌方角落。
        scout_lock(*leader);
        const int center_goal_x = safe(MAP_L - 1 - center_x);
        const int center_goal_y = safe(MAP_U - 1 - center_y);
        const int edge_goal_x = (center_x < 50) ? (MAP_L - 1) : 0;
        const int edge_goal_y = (center_y < 50) ? (MAP_U - 1) : 0;
        if (scout_dd_x < 0 && !scout_center_done &&
            find_distance(leader->BlockDR, leader->BlockUR, center_goal_x, center_goal_y) <= 4.0){
            scout_center_done = true;
        }
        int goal_x = center_goal_x, goal_y = center_goal_y;
        // 还没压到敌营脚下时，终点就是"当前集结点那条线"——集结点只在清空兵线后前移，
        // 所以队伍是一级一级往前压，而不是一路直插敌营。
        // 例外：兵线已清空（probe_line_clear / enemy_wave_cleared）时不再一级一级挪，
        // 直接扑最终目标（武器场），边上的箭塔交给近战扛。
        const bool rally_march = (!wave_cleared() && !probe_line_clear &&
            rally_x >= 0 && rally_target_x >= 0 &&
            find_distance(rally_x, rally_y, rally_target_x, rally_target_y) > RALLY_STOP_DIST);
        // 只有兵线还没清空时，才顺手把挡路的敌建筑一间间清掉；
        // 兵线一清空就直奔武器场（胜利条件），箭塔不再专门去拆。
        int clear_sn = -1, clear_x = -1, clear_y = -1;
        if (probe_line_clear && !wave_cleared() && !enemy_cleared()){
            double best_d = 1e18;
            for (const tagBuilding& b : info.enemy_buildings){
                if (b.Type == BUILDING_SIEGE) continue;          // 武器场留给祭司转化
                double d = find_distance(leader->BlockDR, leader->BlockUR, b.BlockDR, b.BlockUR);
                if (clear_sn < 0 || d < best_d){
                    clear_sn = b.SN; best_d = d;
                    clear_x = b.BlockDR; clear_y = b.BlockUR;
                }
            }
        }
        if (rally_march){ goal_x = rally_x; goal_y = rally_y; }
        else if (clear_sn >= 0){ goal_x = clear_x; goal_y = clear_y; }   // 清场：一间一间拆
        else if (scout_dd_x >= 0){ goal_x = scout_dd_x; goal_y = scout_dd_y; }
        else if (scout_center_done){ goal_x = edge_goal_x; goal_y = edge_goal_y; }

        // 终点按地图形势修一次：水里、资源上、以及贴着建筑的格子都不能当目标
        {
            int gx, gy;
            if (find_standable(goal_x, goal_y, gx, gy, 2, 8)){
                goal_x = gx;
                goal_y = gy;
            }
        }

        // 推进目标：目标点变了才打一条（地图中心 -> 敌方角落 -> 锁定的敌方目标）
        attack_log(LOG_GOAL, "推进目标: " +
                   (rally_march ? QString("集结点 ")
                                : (clear_sn >= 0 ? QString("清场建筑 ")
                                                 : (scout_dd_x >= 0 ? QString("武器场/敌方目标 ")
                                                                    : (scout_center_done ? QString("敌方角落 ")
                                                                                         : QString("地图中心 "))))) +
                   QString::number(goal_x) + "," + QString::number(goal_y));

        if (attack_phase != AP_FIGHT){
            // 已在直接进攻（AP_FIGHT）时别下移动命令覆盖攻击令。
            if (gathered){
                // 人齐了：全队各下一条开环命令，朝推进目标走（不再逐帧微操）
                for (tagArmy& army : info.armies){
                    if (army.Sort == AT_PRIEST) continue;
                    if (army.Sort == AT_STONE_THROWER) continue;
                    const Point g = unit_goal(army.SN, goal_x, goal_y);
                    open_loop_move_to(army, g.x, g.y, false);
                }
            }else{
                // 还没聚齐：就地收拢等大家（开环），队长也不许一个人往前探
                hold_formation(form_x, form_y, true);
            }
            siege_keep_rear(leader, goal_x, goal_y);
        }
    }
}

int fight = 0;
// 阶段管理函数
void manage(){
    // 卡住诊断：每帧扫一遍全军（谁在原地不动就报一条 DebugText）。放在 manage 最前面，
    // 这样不管这一帧是集结、跟队、推进还是防守在驱动军队，卡住的都能被报出来。
    scan_stuck_armies();
    if (now_stage == STAGE_FIRST){
        // 时代升级在所有事情优先级之前
        for (tagBuilding& building : info.buildings){
            if (building.Type == BUILDING_CENTER){
                if (info.civilizationStage == CIVILIZATION_TOOLAGE && info.Meat >= 800 && building.Percent >= 100) {
                    ai.BuildingAction(building.SN, BUILDING_CENTER_UPGRADE);
                    break;
                }
            }
        }
        build(BUILDING_HOME, center_x, center_y, 2, 5, BUILD_HOUSE_WOOD);
        // 人口管理函数
        int farmer_num = int(info.farmers.size()) - 1;
        if (farmer_num <= 9){
            // 开局4个浆果，4个砍树，1个修房子
            collect_fruit(4);
            cut_tree(4);
        } else if (farmer_num <= 16){
            // 先修两个房子，房子修好之后6个浆果
            // 剩下的人打猎
            cut_tree(3);
            if (hunt_final){
                hunt_gazelle(0);
                collect_fruit(6 + farmer_num - 9);
            }else{
                hunt_gazelle(farmer_num - 9);
                collect_fruit(6);
            }
        } else {
            // 6人浆果/农场，5人打猎，1人造房子
            // 剩下的砍树，打猎的结束后：3个采集，2个砍树
            int k = 0;
            if (hunt_final){
                k = 3;
                hunt_gazelle(0);
            }else{
                hunt_gazelle(5);
            }
            if (collect_final){
                if (count_building2(BUILDING_RANGE) < 1){
                    cut_tree(3);
                    dig_gold(3);
                }else{
                    farm(5 + k);
                    dig_gold(1);
                }
            }else{
                collect_fruit(6 + k);
            }
            cut_tree(farmer_num - 11 + (k/2)*2);
        }
        // 造人计划：农民数量在20以内
        if ((farmer_num < 20) && info.Human_MaxNum > int(info.Human_Num) && info.Meat >= BUILDING_CENTER_CREATEFARMER_FOOD){
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_CENTER && (building.ProjectPercent <= 0 || building.ProjectPercent == 100)){
                    ai.BuildingAction(building.SN, BUILDING_CENTER_CREATEFARMER);
                    if (building.ProjectPercent == 0){
                        ai.DebugText("当前人口:" + QString::number(info.Human_Num) + "  农民数量:" + QString::number(farmer_num));
                    }
                    break;
                }
            }
        }
        // 祭司先探路，再狗在箭塔下
        if (int(info.Human_Num) < 16){
            explore();
        } else {
            dodge();
        }
        //时刻防御准备, 在保证升级基础上造兵
        for (tagBuilding& building : info.buildings){
            if (building.Type == BUILDING_GRANARY){
                if (building.ProjectPercent <= 0){
                    ai.BuildingAction(building.SN, BUILDING_GRANARY_ARROWTOWER);
                    break;
                } else if (building.ProjectPercent >= 100){
                    arrow_allowed = 1;
                    break;
                }
            }
        }// 先造箭塔，用来挡住第一波进攻
        if (arrow_allowed == 1 && count_building2(BUILDING_ARROWTOWER) == 1 && count_building(BUILDING_HOME) >= 4){
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_ARROWTOWER && info.Stone >= BUILD_ARROWTOWER_STONE){
                    build(BUILDING_ARROWTOWER, building.BlockDR + 1, building.BlockUR + 1, 2, 2, 0);
                    break;
                }
            }
        }
        defend();
//        army_prepare();
        // 仓库->市场->兵营->靶场、升级伐木、在市场附近继续建房子
        int market_x, markex_y;
        if (count_building(BUILDING_ARROWTOWER) == 2 && count_building2(BUILDING_MARKET) < 1){
            keep_builder();
            if (!buildFarmer.empty()){
                build(BUILDING_MARKET, buildFarmer.front().BlockDR, buildFarmer.front().BlockUR, 3, 1, BUILD_MARKET_WOOD);
            }
        } // 打算改成箭塔早好了就建市场
        if (count_building(BUILDING_MARKET) == 1 && count_building2(BUILDING_ARMYCAMP) < 1){
            keep_builder();
            if (!buildFarmer.empty()){
                build(BUILDING_ARMYCAMP, buildFarmer.front().BlockDR, buildFarmer.front().BlockUR, 3, 1, BUILD_ARMYCAMP_WOOD);
            }
        }
        if (count_building(BUILDING_ARMYCAMP) == 1 && count_building2(BUILDING_RANGE) < 1){
            build(BUILDING_RANGE, safe_x, safe_y, 3, 1, BUILD_RANGE_WOOD);
        }
        for (tagBuilding& building : info.buildings){
            if (building.Type == BUILDING_MARKET && building.Percent >= 100 && info.Wood >= BUILDING_MARKET_WOOD_UPGRADE_WOOD && info.Meat >= BUILDING_MARKET_WOOD_UPGRADE_FOOD){
                market_x = building.BlockDR, markex_y = building.BlockUR;
                ai.BuildingAction(building.SN, BUILDING_MARKET_WOOD_UPGRADE);
            }
        }
        int bowman_count_ = 0;
        for (tagArmy& army : info.armies){
            if (army.Sort == AT_BOWMAN){
                bowman_count_++;
            }
        }
        if (!bowman_count_ && !find_enemy_){
            for(tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_RANGE){
                    if (building.ProjectPercent <= 0 || building.ProjectPercent >= 100){
                        ai.BuildingAction(building.SN, BUILDING_RANGE_CREATE_BOWMAN);
                        break;
                    }
                }
            }
        }
        // 时代升级--进入下一个阶段
        if (info.civilizationStage == CIVILIZATION_BRONZEAGE){
            now_stage = STAGE_SECOND;
        }
        if (collect_final && count_building2(BUILDING_RANGE)){
            build(BUILDING_HOME, center_x, center_y, 2, 7, BUILD_HOUSE_WOOD);
        }
        build_finish();
    }
    if (now_stage == STAGE_SECOND){
        keep_builder();   // 先留好专职建造工，再给其它岗位分人
        // 人口管理函数
        int farmer_num = int(info.farmers.size()) - 1;
         if (1){
            if (info.Gold>= 300){
                // 黄金很多
                // 6人浆果/农场，5人打猎，1人造房子，5人砍树，3人金矿
                // 打猎五个人：2人砍树，3个农场
                int k = 0;
                if (hunt_final){
                    k = 3;
                    hunt_gazelle(0);
                }else{
                    hunt_gazelle(5);
                }
                if (collect_final){
                    farm(7+k);
                }else{
                    collect_fruit(7+k);
                }
                cut_tree(5 + k*2/3);
                dig_gold(1);
            }else{
                // 6人浆果/农场，5人打猎，1人造房子，5人砍树，3人金矿
                // 打猎五个人：2个金矿，3个农场
                int k = 0;
                if (hunt_final){
                    k = 3;
                    hunt_gazelle(0);
                }else{
                    hunt_gazelle(5);
                }
                if (collect_final){
                    farm(6+k);
                }else{
                    collect_fruit(6+k);
                }
                cut_tree(5);
                dig_gold(3+(k/2)*2);
            }
        }
        if (!buildFarmer.empty()){
            build(BUILDING_HOME, buildFarmer.back().BlockDR, buildFarmer.back().BlockUR, 2, 7, BUILD_HOUSE_WOOD);
        }
        int composite_bowman_count_ = 0;
        for (tagArmy& army : info.armies){
            if (army.Sort == AT_COMPOSITE_BOWMAN){
                composite_bowman_count_++;
            }
        }
        // 靶场升级复合弓兵,调研升级,兵营升级阔剑兵
        for (tagBuilding& building : info.buildings){
            if (building.Type == BUILDING_RANGE && (building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_RANGE_UPGRADE_COMPOSITE_BOW_FOOD && info.Wood >= BUILDING_RANGE_UPGRADE_COMPOSITE_BOW_WOOD){
                ai.BuildingAction(building.SN, BUILDING_RANGE_UPGRADE_COMPOSITE_BOW);
                break;
            }
        }
        // 金矿升级，农场升级
        if (composite_bowman_count_ >= 3){
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_MARKET){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_MARKET_GOLD_UPGRADE_FOOD && info.Wood >= BUILDING_MARKET_GOLD_UPGRADE_WOOD){
                        ai.BuildingAction(building.SN, BUILDING_MARKET_GOLD_UPGRADE);
                        break;
                    }
                }
                if (building.Type == BUILDING_MARKET){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_MARKET_CRAFT_UPGRADE_FOOD + 20 && info.Wood >= BUILDING_MARKET_CRAFT_UPGRADE_WOOD){
                        ai.BuildingAction(building.SN, BUILDING_MARKET_CRAFT_UPGRADE);
                        break;
                    }
                }
            }
        }
        if (composite_bowman_count_ >= 2){
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_ARMYCAMP){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_ARMYCAMP_UPGRADE_BROADSWORD_FOOD && info.Gold >= BUILDING_ARMYCAMP_UPGRADE_BROADSWORD_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_ARMYCAMP_UPGRADE_BROADSWORD);
                        break;
                    }
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_ARMYCAMP_RESEARCH_LOGISTICS_FOOD && info.Gold >= BUILDING_ARMYCAMP_RESEARCH_LOGISTICS_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_ARMYCAMP_RESEARCH_LOGISTICS);
                        break;
                    }
                }
                if (building.Type == BUILDING_MARKET){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_MARKET_WHEEL_UPGRADE_FOOD && info.Wood >= BUILDING_MARKET_WHEEL_UPGRADE_WOOD){
                        ai.BuildingAction(building.SN, BUILDING_MARKET_WHEEL_UPGRADE);
                        break;
                    }
                }
            }
        }
        defend();
        dodge();
        army_prepare();
        // 马厩->学院, 箭塔升级
        if (count_building2(BUILDING_STABLE) < 1 && composite_bowman_count_ >= 1 && !buildFarmer.empty()){
            build(BUILDING_STABLE, buildFarmer.back().BlockDR, buildFarmer.back().BlockUR, 3, 1, BUILD_STABLE_WOOD);
        }
        if (count_building(BUILDING_STABLE) >= 1 && count_building2(BUILDING_COLLAGE) < 1 && !buildFarmer.empty()){
            build(BUILDING_COLLAGE, buildFarmer.back().BlockDR, buildFarmer.back().BlockUR, 3, 1, BUILD_COLLAGE_WOOD);
        }
        // 造人计划：农民数量在20以内
        if ((farmer_num < 20) && info.Human_MaxNum > int(info.Human_Num) && info.Meat >= BUILDING_CENTER_CREATEFARMER_FOOD){
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_CENTER && (building.ProjectPercent <= 0 || building.ProjectPercent == 100)){
                    ai.BuildingAction(building.SN, BUILDING_CENTER_CREATEFARMER);
                    if (building.ProjectPercent == 0){
                        ai.DebugText("当前人口:" + QString::number(info.Human_Num) + "  农民数量:" + QString::number(farmer_num));
                    }
                    break;
                }
            }
        }
        if (composite_bowman_count_ >= 2 && count_building(BUILDING_STABLE) >= 1 && count_building(BUILDING_COLLAGE) >= 1){
            if (!buildFarmer.empty()){
                build(BUILDING_HOME, buildFarmer.back().BlockDR, buildFarmer.back().BlockUR, 2, 13, BUILD_HOUSE_WOOD);
            }
            if (!collect_final){
                resource_stock(RESOURCE_BUSH, BUILDING_GRANARY);
            }
            resource_stock(RESOURCE_GOLD, BUILDING_STOCK);
        }
        build_finish();
        detect_wave();
    }
    if (now_stage == STAGE_THIRD){
        keep_builder();   // 先留好专职建造工，再给其它岗位分人
        // 金矿升级，农场升级
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_MARKET){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_MARKET_GOLD_UPGRADE_FOOD && info.Wood >= BUILDING_MARKET_GOLD_UPGRADE_WOOD){
                        ai.BuildingAction(building.SN, BUILDING_MARKET_GOLD_UPGRADE);
                        break;
                    }
                }
                if (building.Type == BUILDING_MARKET){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_MARKET_CRAFT_UPGRADE_FOOD + 20 && info.Wood >= BUILDING_MARKET_CRAFT_UPGRADE_WOOD){
                        ai.BuildingAction(building.SN, BUILDING_MARKET_CRAFT_UPGRADE);
                        break;
                    }
                }
            }
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_ARMYCAMP){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_ARMYCAMP_UPGRADE_BROADSWORD_FOOD && info.Gold >= BUILDING_ARMYCAMP_UPGRADE_BROADSWORD_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_ARMYCAMP_UPGRADE_BROADSWORD);
                        break;
                    }
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_ARMYCAMP_RESEARCH_LOGISTICS_FOOD && info.Gold >= BUILDING_ARMYCAMP_RESEARCH_LOGISTICS_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_ARMYCAMP_RESEARCH_LOGISTICS);
                        break;
                    }
                }
                if (building.Type == BUILDING_MARKET){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_MARKET_WHEEL_UPGRADE_FOOD && info.Wood >= BUILDING_MARKET_WHEEL_UPGRADE_WOOD){
                        ai.BuildingAction(building.SN, BUILDING_MARKET_WHEEL_UPGRADE);
                        break;
                    }
                }
            }
        int farmer_num = int(info.farmers.size()) - 1;
        if (farmer_num >= 20){
            if (fight){
                int dd = 0;
                if (info.Gold >= 300){
                    dd = 3;
                }
                int jj = 0;
                if (info.Wood >= 500){
                    jj = 3;
                }
                int k = 0;
                if (hunt_final){
                    k = 5;
                    hunt_gazelle(0);
                }else{
                    hunt_gazelle(5);
                }
                if (collect_final){
                    farm(7+k+dd);
                }else{
                    collect_fruit(7+k+dd);
                }
                cut_tree(3 - jj);
                dig_gold(3 - dd + jj);
            }else{
            // 黄金很多
            // 6人浆果/农场，5人打猎，1人造房子，5人砍树，3人金矿
            // 打猎五个人：2人砍树，3个农场
                int k = 0;
                int dd = 0;
                if (info.Gold >= 400){
                    dd = 2;
                }
                int jj = 0;
                if (info.Wood >= 500){
                    jj = 5;
                }
                if (hunt_final){
                    k = 3;
                    hunt_gazelle(0);
                }else{
                    hunt_gazelle(5);
                }
                if (collect_final){
                    farm(6+k+dd);
                }else{
                    collect_fruit(6+k+dd);
                }
                cut_tree(5 + k*2/3 - jj);
                dig_gold(2 - dd + jj);
            }
        }
        // 造人计划：农民数量在20以内
        if ((farmer_num < 20) && info.Human_MaxNum > int(info.Human_Num) && info.Meat >= BUILDING_CENTER_CREATEFARMER_FOOD){
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_CENTER && (building.ProjectPercent <= 0 || building.ProjectPercent == 100)){
                    ai.BuildingAction(building.SN, BUILDING_CENTER_CREATEFARMER);
                    if (building.ProjectPercent == 0){
                        ai.DebugText("当前人口:" + QString::number(info.Human_Num) + "  农民数量:" + QString::number(farmer_num));
                    }
                    break;
                }
            }
        }
        build_finish();
        army_prepare();
        if (int(info.Human_Num) >= 50){
            if (!fight) attack_log(LOG_FIGHT, "人口 ≥ 50，进入总攻阶段（fight=1）");
            fight = 1;
        }
        if (fight && info.armies.size() >= ASSAULT_MIN_ARMY){
            attack();
        }
        if (!fight){
            defend();
        }
        if (!buildFarmer.empty()){
            build(BUILDING_HOME, buildFarmer.back().BlockDR, buildFarmer.back().BlockUR, 2, 13, BUILD_HOUSE_WOOD);
        }
    }
}
void UsrAI::processData()
{
    // 游戏已经结束：不再读写任何引擎/全局数据，安静等进程退出（见上面 usrAI_onGameOver）
    if (g_usrAI_over) return;
    // 第一次跑就把"游戏结束"广播挂上（只能在 UsrAI.cpp 里挂，所以从这儿挂）
    if (!g_usrAI_hooked && g_mainWidget != nullptr){
        g_usrAI_hooked = true;
        g_mainWidget->GameOverBroadCast.subscribe(&usrAI_onGameOver);
    }
    //DebugText(QString::number(center_x) + "," + QString::number(center_y));
    info = getInfo();
    mmap();
    record_enemy_contact();
    update_walk_ok();          // 记下己方单位走过的格子，供进攻时"沿着验证过的路走"
    refreshFarmerList();
    update_blood_watch();      // 记录每帧血量：勾引判"有没有人受伤"用
    manage();
    ai.CommitInstruction();

}
