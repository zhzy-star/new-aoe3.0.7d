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

tagInfo info;
int my_map[100][100];
int center_x, center_y = 0, center_SN;
int stock_advance = 0;      // 仓库科技全部升完 = 1（之前不主动进攻）
enum stage{STAGE_FIRST, STAGE_SECOND, STAGE_THIRD};
stage now_stage = STAGE_FIRST;

// 进攻状态：先记录敌情，再在敌我之间的安全位置集结，最后才允许推进。
static const int ASSAULT_MIN_ARMY = 16;
static const int RALLY_BACKOFF = 8;
static bool assault_started = false;
static int last_enemy_contact_x = -1;
static int last_enemy_contact_y = -1;
static int last_enemy_contact_frame = -1;
static int rally_x = -1;
static int rally_y = -1;
static int rally_target_x = -1;
static int rally_target_y = -1;

// 拉扯突击者：一次只保留一个，回到初始位置后才恢复为普通战斗单位。
static int skirmisher_sn = -1;
static int skirmisher_home_x = -1;
static int skirmisher_home_y = -1;
static bool skirmisher_retreating = false;
static bool skirmisher_done = false;
static int skirmisher_last_command_frame = -100000;
static std::vector<int> attack_guard_sn;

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
        int k = 0;
        switch (building.Type) {
            case BUILDING_CENTER:
            case BUILDING_FARM:
            case BUILDING_ARMYCAMP:
            case BUILDING_MARKET:
            case BUILDING_STOCK:
            case BUILDING_GRANARY:
            case BUILDING_STABLE:
            case BUILDING_RANGE:
            case BUILDING_COLLAGE:
                k = 3;
                break;
            case BUILDING_HOME:
            case BUILDING_ARROWTOWER:
                k = 2;
                break;
            default:
                break;
        }
        for (int i = 0; i < k; i++){
            for (int j = 0; j < k; j++){
                my_map[building.BlockDR+i][building.BlockUR+j] += building.Type;
            }
        } // 建筑有占地面积，而遍历只能遍历到左上角
    }
    for (tagResource& resource: info.resources){
        my_map[resource.BlockDR][resource.BlockUR] = 200;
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
int find_object(int x, int y, int type, int flag){
    // flag -- 如果为1则不考虑资源血量，如果为0则只杀有血量的
    int f = 0;
    double distance;
    int aim_SN = -1;
    for (tagResource& resource : info.resources){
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
        if (resource.Type == RESOURCE_GAZELLE){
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
        hunt_target_sn = find_object(huntFarmer.front().BlockDR, huntFarmer.front().BlockUR, RESOURCE_GAZELLE, 0);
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
                ai.HumanAction(farmer.SN, find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_GAZELLE, 1));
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
        if (resource.Type == RESOURCE_BUSH){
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
        if (resource.Type == RESOURCE_BUSH) bush_sn.insert(resource.SN);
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
            int bush = find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_BUSH, 1);
            if (bush != -1){
                ai.HumanAction(farmer.SN, bush);
                room--;
                continue;
            }
        }
        if (!few_bush) continue;
        // 采集名额已满：剩下的人不下岗，留在 collectFarmer 里先去砍树攒资源
        int tree = find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_TREE, 1);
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

static bool can_pass(int x, int y){
    int t = (*info.theMap)[x][y].type;
    if (t == MAPPATTERN_OCEAN) return false;            // 海/河：不能走
    if (my_map[x][y] >= 100 && my_map[x][y] < 300) return false;   // 建筑/资源占格
    return true;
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
    int enemy_x = last_enemy_contact_x;
    int enemy_y = last_enemy_contact_y;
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

    rally_x = safe(enemy_x + int(dx / len * RALLY_BACKOFF + (dx >= 0 ? 0.5 : -0.5)));
    rally_y = safe(enemy_y + int(dy / len * RALLY_BACKOFF + (dy >= 0 ? 0.5 : -0.5)));
    if (!can_pass(rally_x, rally_y)){
        bool found = false;
        for (int r = 1; r <= 4 && !found; r++){
            for (int ox = -r; ox <= r && !found; ox++){
                for (int oy = -r; oy <= r; oy++){
                    if (abs(ox) != r && abs(oy) != r) continue;
                    int tx = safe(rally_x + ox), ty = safe(rally_y + oy);
                    if (can_pass(tx, ty)){
                        rally_x = tx;
                        rally_y = ty;
                        found = true;
                        break;
                    }
                }
            }
        }
        if (!found) return false;
    }
    ai.DebugText("进攻集结点: " + QString::number(rally_x) + "," + QString::number(rally_y));
    return true;
}

// 在集结点周围使用 5*5 区域。中心拥堵时，引擎会判目标不可达，外围格子可以持续补位。
static vector<Point> rally_positions(){
    vector<Point> positions;
    if (rally_x < 0 || rally_y < 0) return positions;
    for (int radius = 2; radius >= 0; radius--){
        for (int dx = -radius; dx <= radius; dx++){
            for (int dy = -radius; dy <= radius; dy++){
                if (abs(dx) != radius && abs(dy) != radius) continue;
                int x = safe(rally_x + dx), y = safe(rally_y + dy);
                if (can_pass(x, y)) positions.push_back(Point(x, y));
            }
        }
    }
    return positions;
}

// 进攻前的集结状态机。返回 true 才允许后续 attack() 推进和接战。
static bool gather_army(){
    if (assault_started) return true;
    if (!stock_advance) return false;

    int alive = 0;
    tagArmy* priest = nullptr;
    for (tagArmy& army : info.armies){
        if (army.Blood <= 0) continue;
        alive++;
        if (army.Sort == AT_PRIEST) priest = &army;
    }
    if (alive < ASSAULT_MIN_ARMY){
        return false;
    }

    // 尚未发现敌情时完全交给原 attack() 队长探路逻辑，不新增另一套探路命令。
    if (last_enemy_contact_x < 0) return false;
    if (rally_x < 0 && !choose_rally_point()) return false;

    vector<Point> positions = rally_positions();
    if (positions.empty()) return false;
    int slot_index = 0;
    int priest_slot = 0;
    double priest_best = -1.0;
    for (int i = 0; i < (int)positions.size(); i++){
        double d = find_distance(positions[i].x, positions[i].y, last_enemy_contact_x, last_enemy_contact_y);
        if (d > priest_best){ priest_best = d; priest_slot = i; }
    }

    int near_count = 0;
    for (tagArmy& army : info.armies){
        if (army.Blood <= 0) continue;
        if (army.Sort == AT_PRIEST){
            if (army.NowState == HUMAN_STATE_IDLE && find_distance(army.BlockDR, army.BlockUR,
                    positions[priest_slot].x, positions[priest_slot].y) > 2.5){
                ai.HumanMove(army.SN, (positions[priest_slot].x + 0.5) * BLOCKSIDELENGTH,
                             (positions[priest_slot].y + 0.5) * BLOCKSIDELENGTH);
            }
            if (find_distance(army.BlockDR, army.BlockUR, rally_x, rally_y) <= 5.0) near_count++;
            continue;
        }
        if (slot_index == priest_slot) slot_index++;
        if (slot_index >= (int)positions.size()) slot_index = (int)positions.size() - 1;
        const Point& rally_position = positions[slot_index++];
        if (army.NowState == HUMAN_STATE_IDLE && find_distance(army.BlockDR, army.BlockUR, rally_position.x, rally_position.y) > 2.5){
            ai.HumanMove(army.SN, (rally_position.x + 0.5) * BLOCKSIDELENGTH,
                         (rally_position.y + 0.5) * BLOCKSIDELENGTH);
        }
        if (find_distance(army.BlockDR, army.BlockUR, rally_x, rally_y) <= 5.0) near_count++;
    }

    int required = int(alive * 0.70);
    if (required < 12) required = 12;
    if (near_count >= required && priest != nullptr &&
        find_distance(priest->BlockDR, priest->BlockUR, rally_x, rally_y) <= 5.0){
        assault_started = true;
        ai.DebugText("军队集结完成，开始拉扯进攻");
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
        ai.DebugText("突击者阵亡，重新选择");
        skirmisher_sn = -1;
        skirmisher_retreating = false;
        skirmisher_done = false;
    }
    if (skirmisher_done) return false;

    const int target_x = rally_target_x >= 0 ? rally_target_x
        : (last_enemy_contact_x >= 0 ? last_enemy_contact_x : safe(MAP_L - 1 - center_x));
    const int target_y = rally_target_y >= 0 ? rally_target_y
        : (last_enemy_contact_y >= 0 ? last_enemy_contact_y : safe(MAP_U - 1 - center_y));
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
        ai.DebugText("选定突击者: " + QString::number(skirmisher_sn));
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

    if (threatened) skirmisher_retreating = true;
    if (skirmisher_retreating){
        if (find_distance(skirmisher->BlockDR, skirmisher->BlockUR,
                          skirmisher_home_x, skirmisher_home_y) <= 2.5){
            skirmisher_retreating = false;
            skirmisher_done = true;
            ai.DebugText("突击者返回，解除突击者身份");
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

    // 突击者探路时，主力只向敌方角落推进 1~2 格；投石车留在队形后方。
    if (leader != nullptr){
        double ldx = double(target_x - leader->BlockDR);
        double ldy = double(target_y - leader->BlockUR);
        double llen = sqrt(ldx * ldx + ldy * ldy);
        if (llen > 0.001){
            for (tagArmy& army : info.armies){
                if (army.Blood <= 0 || army.Sort == AT_PRIEST || army.Sort == AT_STONE_THROWER ||
                    army.SN == skirmisher->SN || army.NowState != HUMAN_STATE_IDLE) continue;
                int tx = safe(army.BlockDR + int(ldx / llen * 2.0 + (ldx >= 0 ? 0.5 : -0.5)));
                int ty = safe(army.BlockUR + int(ldy / llen * 2.0 + (ldy >= 0 ? 0.5 : -0.5)));
                if (find_distance(army.BlockDR, army.BlockUR, tx, ty) >= 1.0){
                    ai.HumanMove(army.SN, (tx + 0.5) * BLOCKSIDELENGTH,
                                 (ty + 0.5) * BLOCKSIDELENGTH);
                }
            }
            for (tagArmy& army : info.armies){
                if (army.Sort != AT_STONE_THROWER || army.Blood <= 0 || army.NowState != HUMAN_STATE_IDLE) continue;
                int tx = safe(leader->BlockDR - int(ldx / llen * 4.0));
                int ty = safe(leader->BlockUR - int(ldy / llen * 4.0));
                if (find_distance(army.BlockDR, army.BlockUR, tx, ty) > 3.0){
                    ai.HumanMove(army.SN, (tx + 0.5) * BLOCKSIDELENGTH,
                                 (ty + 0.5) * BLOCKSIDELENGTH);
                }
            }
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

    while ((int)attack_guard_sn.size() < 5){
        int candidate = -1;
        double best = 1e18;
        for (const tagArmy& army : info.armies){
            if (army.Blood <= 0 || army.Sort == AT_PRIEST ||
                army.Sort == AT_STONE_THROWER || army.SN == skirmisher_sn ||
                (leader != nullptr && army.SN == leader->SN)) continue;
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
    for (int i = 0; i < (int)attack_guard_sn.size() && i < 5; i++){
        for (tagArmy& army : info.armies){
            if (army.SN != attack_guard_sn[i] || army.Blood <= 0) continue;
            int tx = safe(priest->BlockDR + guard_dx[i]);
            int ty = safe(priest->BlockUR + guard_dy[i]);
            if (army.NowState == HUMAN_STATE_IDLE &&
                find_distance(army.BlockDR, army.BlockUR, tx, ty) > 2.5){
                ai.HumanMove(army.SN, (tx + 0.5) * BLOCKSIDELENGTH,
                             (ty + 0.5) * BLOCKSIDELENGTH);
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
    int target_sn = -1;
    double best = -1e18;
    for (const tagArmy& enemy : info.enemy_armies){
        double d = find_distance(priest->BlockDR, priest->BlockUR,
                                 enemy.BlockDR, enemy.BlockUR);
        if (d > double(DIS_PRIEST)) continue;
        double score = -d;
        if (enemy.Sort == AT_STONE_THROWER) score += 10000.0;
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

// 祭司统一处理（defend / dodge / attack 都走这里，不造新塔，只靠自己走位）：
//   ① 射程内有敌人且不在休整期 -> 优先转化；防守时投石车（攻城武器）排最前，
//      略超出射程（最多 4 格）也先往它那边压，由引擎的"移动->攻击"阶段走进射程；
//   ② 否则躲到"敌人 -> 箭塔 -> 祭司"一条线上（箭塔身后 3 格）；
//      箭塔全没了就回市镇中心；没敌人就回两塔之间的家；
//   ③ 站到位后再给身边残血的队友回血。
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

    // ③ 站位点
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

    // ④ 没到位先走位；到位后，只有"脱战"（身边没有敌人威胁）才回血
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
        bool locked = false;                   // 已瞄准的敌人是否仍在射程内
        for (const tagArmy& enemy : info.enemy_armies){
            const int dx = enemy.BlockDR - tower.BlockDR;
            const int dy = enemy.BlockUR - tower.BlockUR;
            const int d2 = dx * dx + dy * dy;
            if (enemy.SN == tower.Project && d2 <= tower_r2) locked = true;   // 只有还在射程内才算锁定
            if (d2 > tower_r2) continue;                                      // 射程外不参与选择
            if (fallback == -1 || d2 < fallback_d2){
                fallback = enemy.SN;
                fallback_d2 = d2;
            }
            if (enemy.WorkObjectSN == priest_SN &&
                (protect_priest != 1 || is_enemy_ranged(enemy))){
                if (prime == -1 || d2 < prime_d2){
                    prime = enemy.SN;
                    prime_d2 = d2;
                }
            }
        }
        if (locked) continue;                                  // 瞄准的那个还在射程内 -> 不换、不重下
        int target = (prime != -1) ? prime : fallback;         // 优先目标不在射程内 -> 退回最近敌人
        if (target != -1) ai.HumanAction(tower.SN, target);    // 新锁定/换目标（会自动撤销旧关系）
        else if (tower.Project != -1) ai.BuildingAction(tower.SN, 0);   // 目标已出射程 -> 撤销瞄准
    }
    // ② 军队：同样只遍历视野内的敌人；只在空闲时才下命令，避免打断已在执行的攻击
    //    （祭司不在这里处理，统一交给 priest_guard()：能转化就转化，否则躲箭塔背后）
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_PRIEST) continue;
        if (army.NowState != HUMAN_STATE_IDLE) continue;
        int target = -1;
        for (const tagArmy& enemy : info.enemy_armies){
            if (protect_priest == 1){
                if (enemy.WorkObjectSN == priest_SN && is_enemy_ranged(enemy)){
                    if (target == -1){
                        target = enemy.SN;
                    }
                }
            }else if (protect_priest == 2){
                if (enemy.WorkObjectSN == priest_SN && target == -1){
                    target = enemy.SN;
                }
            }else{
                if (target == -1){
                    target = enemy.SN;
                }
            }
        }
        if (target != -1) ai.HumanAction(army.SN, target);
    }
    // ③ 军队：在脱战的时候围着祭司
    if (info.enemy_armies.empty()){
        int priest_x = -1, priest_y = -1;
        for (tagArmy& army : info.armies){
            if (army.Sort == AT_PRIEST){
                priest_x = army.BlockDR;
                priest_y = army.BlockUR;
                break;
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
static const double EXPLORE_RADIUS = 10.0;   // 9 个大格
// 8 个方向的单位向量（含对角）
static const double DIR8[8][2] = {
    { 1,  0}, { 1,  1}, { 0,  1}, {-1,  1},
    {-1,  0}, {-1, -1}, { 0, -1}, { 1, -1}
};
// 计算第 idx 个巡逻点（以中心为圆心，半径 R）
void get_explore_point(int idx, double& px, double& py){
    px = safe(center_x + DIR8[idx][0] * EXPLORE_RADIUS);
    py = safe(center_y + DIR8[idx][1] * EXPLORE_RADIUS);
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

    double tx = -1, ty = -1;

    // 开局：先绕市镇中心半径 EXPLORE_RADIUS 的 4 个点（东南西北）各走一趟开视野，
    // 4 个点都走完（explore_corner_done）之后，才进入下面的资源遍历
    if (!explore_corner_done){
        get_corner_point(explore_corner_index, tx, ty);
        explore_adjust_point(tx, ty);   // 目标点压在资源/水上就挪到旁边能站的格
        // 卡死检测：连着十几帧没挪窝（点在河对岸/被围住）就跳过这个点
        if (fabs(flamen->BlockDR - corner_stuck_x) < 0.5 && fabs(flamen->BlockUR - corner_stuck_y) < 0.5){
            corner_stuck_cnt++;
        }else{
            corner_stuck_cnt = 0;
            corner_stuck_x = flamen->BlockDR;
            corner_stuck_y = flamen->BlockUR;
        }
        bool reached = find_distance(flamen->BlockDR, flamen->BlockUR, tx, ty) <= 3;
        if (reached || corner_stuck_cnt >= 12){
            corner_stuck_cnt = 0;
            explore_corner_index++;
            if (explore_corner_index >= 4){        // 4 个点走完 -> 本帧收尾，下一帧开始遍历资源
                explore_corner_done = true;
                explore_last_x = -1;               // 换阶段，强制下面重新下发
                explore_last_y = -1;
            }else{
                get_corner_point(explore_corner_index, tx, ty);
                explore_adjust_point(tx, ty);
            }
        }
        clamp_explore_point(tx, ty);               // 硬性范围：不许离开市镇中心半径 16
        if (!explore_corner_done){
            // 走 4 个点这个阶段只做这一件事，做完就返回
            if (fabs(tx - explore_last_x) < 0.01 && fabs(ty - explore_last_y) < 0.01){
                if (flamen->NowState == HUMAN_STATE_IDLE){
                    ai.HumanMove(flamen->SN, tx * 35.5, ty * 35.5);
                }
                return;
            }
            ai.DebugText("祭司探路：绕市中心走到 " + QString::number(int(tx)) + "," + QString::number(int(ty)));
            ai.HumanMove(flamen->SN, tx * 35.5, ty * 35.5);
            explore_last_x = tx;
            explore_last_y = ty;
            return;
        }
    }

    // 2. 挑一个还没走访过的资源（一轮走完就清空记录重来，这一轮新探到的资源会被带上）
    int in_range_cnt = 0;                                  // 圈内可见资源数（只在这些里面轮）
    for (tagResource& resource : info.resources){
        if (in_explore_range(resource.BlockDR, resource.BlockUR)) in_range_cnt++;
    }
    if ((int)visit_done.size() >= in_range_cnt){
        visit_done.clear();
        visit_target_sn = -1;
    }
    tagResource* target = nullptr;
    for (tagResource& resource : info.resources){
        if (resource.SN == visit_target_sn && in_explore_range(resource.BlockDR, resource.BlockUR)){
            target = &resource;
            break;
        }
    }
    if (target == nullptr){
        double best = -1;
        for (tagResource& resource : info.resources){
            if (visit_done.count(resource.SN)) continue;
            if (!in_explore_range(resource.BlockDR, resource.BlockUR)) continue;   // 超出半径 16 的资源不去
            double d = find_distance(flamen->BlockDR, flamen->BlockUR, resource.BlockDR, resource.BlockUR);
            if (best < 0 || d < best){
                best = d;
                target = &resource;
            }
        }
        if (target != nullptr){
            visit_target_sn = target->SN;
            explore_last_x = -1;      // 换目标了，强制重新下发
            explore_last_y = -1;
        }
    }

    if (target != nullptr){
        // 2.1 走访资源：走到就记下来，下一帧自动挑下一个
        tx = target->BlockDR;
        ty = target->BlockUR;
        if (fabs(flamen->BlockDR - visit_stuck_x) < 0.5 && fabs(flamen->BlockUR - visit_stuck_y) < 0.5){
            visit_stuck_cnt++;
        }else{
            visit_stuck_cnt = 0;
            visit_stuck_x = flamen->BlockDR;
            visit_stuck_y = flamen->BlockUR;
        }
        if (visit_stuck_cnt >= 12){       // 连着十几帧没挪窝（资源在海对面/被围住）-> 当作走到过，换下一个
            visit_done.insert(visit_target_sn);
            visit_target_sn = -1;
            visit_stuck_cnt = 0;
            return;
        }
        if (find_distance(flamen->BlockDR, flamen->BlockUR, tx, ty) <= 3){
            visit_done.insert(target->SN);
            visit_target_sn = -1;
            visit_stuck_cnt = 0;
            return;
        }
    }else{
        // 2.2 没有可走访的资源 -> 原来的 8 方向巡逻
        get_explore_point(explore_index, tx, ty);
        int tries = 0;
        while (((*info.theMap)[int(tx)][int(ty)].type != MAPPATTERN_GRASS || my_map[(int)tx][(int)ty] != 0) && tries < 8){
            explore_index = (explore_index + 1) % 8;
            get_explore_point(explore_index, tx, ty);
            tries++;
        }
        if (tries >= 8){                  // 8 个方向都不可用 -> 回中心
            tx = center_x;
            ty = center_y;
        }
        if (find_distance(flamen->BlockDR, flamen->BlockUR, tx, ty) <= 3){
            explore_index = (explore_index + 1) % 8;   // 到达 -> 切换到下一个巡逻点
            get_explore_point(explore_index, tx, ty);
        }
    }

    // 硬性范围：不管走资源还是巡逻，目标点一律拉回以市镇中心为圆心、半径 EXPLORE_MAX_R 的圈内
    clamp_explore_point(tx, ty);

    // 3. 目标点和上次一样，但祭司可能已经停了（被打断等）-> 补一次指令
    if (fabs(tx - explore_last_x) < 0.01 && fabs(ty - explore_last_y) < 0.01){
        if (flamen->NowState == HUMAN_STATE_IDLE){
            ai.HumanMove(flamen->SN, tx* 35.5, ty* 35.5);
        }
        return;
    }

    // 4. 下发新目标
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
            if (count >= 3) stock_advance = 1;
        }
    }
}

// 波次检测
void detect_wave(){
    // 第三波特有的兵种：投石车、四马战车、骑兵，前两波不会出现，
    // 一旦在视野里看到它们，说明第三波的兵已经来了
    static int third_wave_seen_frame = -1;
    static int enemy_empty_since_frame = -1;
    if (third_wave_seen_frame < 0){
        for (const tagArmy& enemy : info.enemy_armies){
            if (enemy.Sort == AT_STONE_THROWER || enemy.Sort == AT_CHARIOT || enemy.Sort == AT_CAVALRY){
                third_wave_seen_frame = info.GameFrame;
                ai.DebugText("第三波来了");
                break;
            }
        }
    }
    if (third_wave_seen_frame < 0) return;

    // 先给第三波敌军到齐、交战留出时间，再根据视野判断波次是否结束。
    const int WAVE_WAIT_MS = 20000;
    const int EMPTY_CONFIRM_MS = 3000;
    if (1LL * (info.GameFrame - third_wave_seen_frame) * TimePerFrame < WAVE_WAIT_MS) return;

    // enemy_armies 只包含当前可见的敌军；短暂离开视野不能算打败。
    if (!info.enemy_armies.empty()){
        enemy_empty_since_frame = -1;
        return;
    }
    if (enemy_empty_since_frame < 0) enemy_empty_since_frame = info.GameFrame;
    if (1LL * (info.GameFrame - enemy_empty_since_frame) * TimePerFrame >= EMPTY_CONFIRM_MS){
        ai.DebugText("第三波结束，进入第三阶段");
        now_stage = STAGE_THIRD;
    }
}

// 进攻
void attack(){
    // 探索的时候由祭司作为主c，其他兵种围绕在他旁边，半径为10
    // 脱战时祭司回血，进攻时其他兵一起上
    // 探索的思路类似深度优先，但是以市镇中心作为起点，猜测市镇中心中心对称的地方为最终目的地

    // ① 找祭司（留守家里回血）和探路队长（视野优先：弓兵看得远，能提前发现地形和目标）
    tagArmy* priest = nullptr;
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_PRIEST){
            priest = &army;
            priest_SN = army.SN;
            break;
        }
    }
    // 探路单位全场只锁一个：选出 SN 之后就一直是它（除非它死了）。
    // 以前每帧都重新挑"视野最高的那个"，新弓兵一出厂队长就换人，
    // 队伍一会儿围着这个、一会儿围着那个 —— 现在不会了。
    tagArmy* leader = nullptr;
    static int scout_sn = -1;
    for (tagArmy& army : info.armies){
        if (army.SN == scout_sn){
            leader = &army;
            break;
        }
    }
    if (leader == nullptr){
        // 视野从高到低：复合弓(9) / 战车弓(9) / 升级弓(8) / 弓箭手(7)，再退到骑兵、战车、侦察兵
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
    if (leader == nullptr) leader = priest;      // 连弓兵都没有，只能先让祭司顶一下（这种情况不锁定 SN）

    // ② 探路方向：aim = 市镇中心的中心对称点（猜的敌方老家），
    //    只作为"该往哪边推进"的打分参考，不再预生成四个象限的角点队列。
    static int aim_x = -1, aim_y = -1;
    if (aim_x < 0){
        aim_x = safe(MAP_L - 1 - center_x);
        aim_y = safe(MAP_U - 1 - center_y);
    }

    // ②' 最终目标检测：探路过程中一旦看到敌方建筑或敌方军队，就把它的位置锁成 dd_x/dd_y。
    //     锁定之后就不再挑探路目标了，全队直接压向这个点。建筑优先（那才是胜负手），
    //     没看到建筑才退而用看到的敌军位置。
    static int dd_x = -1, dd_y = -1;
    if (dd_x < 0){
        int fx = leader ? leader->BlockDR : center_x;
        int fy = leader ? leader->BlockUR : center_y;
        double best = -1;
        for (const tagBuilding& b : info.enemy_buildings){
            double d = find_distance(fx, fy, b.BlockDR, b.BlockUR);
            if (best < 0 || d < best){ best = d; dd_x = b.BlockDR; dd_y = b.BlockUR; }
        }
        if (dd_x < 0){
            for (const tagArmy& e : info.enemy_armies){
                double d = find_distance(fx, fy, e.BlockDR, e.BlockUR);
                if (best < 0 || d < best){ best = d; dd_x = e.BlockDR; dd_y = e.BlockUR; }
            }
        }
        if (dd_x >= 0){
            ai.DebugText("锁定最终目标 dd: " + QString::number(dd_x) + "," + QString::number(dd_y));
        }
    }

    // ③ 交战线：enemy_armies 带着一段时间的"见过就算看得见"记忆，
    //    所以不能"有敌人就全军出击"，只有敌人真的凑到队长跟前才算进攻
    // 发现敌情后先按仓库状态机和人口规模集结。集结完成前不让原有交战、拆家
    // 命令提前触发；没有敌情时继续执行下面原封不动的队长探路逻辑。
    bool rally_waiting = false;
    if (stock_advance && (int)info.armies.size() >= ASSAULT_MIN_ARMY &&
        last_enemy_contact_x >= 0){
        rally_waiting = !gather_army() && !assault_started;
    }

    const double ATTACK_R = 12.0;                 // 大约一个祭司视野，队伍前后拉不开
    auto near_party = [&](int x, int y)->bool{
        if (leader){
            return find_distance(leader->BlockDR, leader->BlockUR, x, y) <= ATTACK_R;
        }
        for (tagArmy& army : info.armies){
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

    // ④ 打起来了 -> 全体集火同一个目标（伤害集中、先秒一个），祭司单独处理（见 ⑤）
    if (rally_waiting) return;
    if (assault_started && run_skirmisher(leader)) return;

    if (in_battle){
        // 集火目标：正在打祭司的最优先，其次远程，最后离队长最近的；
        // 只要它还活着、还在队伍跟前就一直打它，不每帧换目标（换来换去等于没集火）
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
                if (enemy.WorkObjectSN == priest_SN) score += 200;   // 谁打祭司先集火谁
                if (is_enemy_ranged(enemy))          score += 50;
                if (focus_sn == -1 || score > best_score){
                    focus_sn = enemy.SN;
                    best_score = score;
                }
            }
        }
        if (focus_sn != -1){
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_PRIEST) continue;               // 祭司放到 ⑤ 里单独处理
                if (army.NowState != HUMAN_STATE_IDLE) continue;
                ai.HumanAction(army.SN, focus_sn);                  // 所有人同一个目标
            }
        }
    }

    // ⑤ 祭司：血 > 60 就加入战队、走在队伍最后面（负责转化）；
    //    血 ≤ 60（或没队长）就回家待着——走 priest_guard()：躲箭塔背后 / 塔没了回市镇中心 / 脱战回血
    if (in_battle) focus_enemy_siege(leader);

    if (priest && leader && leader != priest && priest->Blood > 60){
        if (priest->NowState == HUMAN_STATE_IDLE){
            // 5.1 射程内有敌人且不在休整期 -> 转化
            int convert_target = -1;
            double best_score = 0;
            if (priest->ConvertCooldown <= 0){
                for (const tagArmy& enemy : info.enemy_armies){
                    double dis = find_distance(priest->BlockDR, priest->BlockUR, enemy.BlockDR, enemy.BlockUR);
                    if (dis > double(DIS_PRIEST)) continue;
                    double score = -dis;
                    if (enemy.WorkObjectSN == priest->SN) score += 100;   // 正在打自己的最优先
                    if (is_enemy_ranged(enemy))            score += 30;
                    if (convert_target == -1 || score > best_score){
                        convert_target = enemy.SN;
                        best_score = score;
                    }
                }
            }
            if (convert_target != -1){
                ai.HumanAction(priest->SN, convert_target);
            }else{
                // 5.2 站位：背对"队长最近的敌人"（没敌人在附近就背对 aim）站到队长后面 REAR 格，
                //     也就是队伍最后面，不跟其他人挤在前面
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
                const int REAR = int(EXPLORE_RADIUS);      // 10 格，刚好在护卫圈后面
                int hx = safe(leader->BlockDR + int(bx / blen * REAR + (bx >= 0 ? 0.5 : -0.5)));
                int hy = safe(leader->BlockUR + int(by / blen * REAR + (by >= 0 ? 0.5 : -0.5)));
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
                    // 5.3 站到位了：身边没有敌人（脱战）才给残血队友回血
                    bool foe_near = false;
                    for (const tagArmy& enemy : info.enemy_armies){
                        if (find_distance(priest->BlockDR, priest->BlockUR, enemy.BlockDR, enemy.BlockUR) <= 18.0){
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
                        if (heal_target != -1) ai.HumanAction(priest->SN, heal_target);
                    }
                }
            }
        }
    }else{
        priest_guard();      // 血少 / 没有队长 -> 回家、躲塔、脱战回血那套
    }

    // 在原有祭司处理之后追加优先级：投石车、高血量单位、普通远程单位。
    priest_priority_convert(priest);
    maintain_priest_guard(priest, leader);
    if (in_battle) pinpoint_enemy_siege(leader);

    if (in_battle) return;     // 打起来了就只打仗，不再走拆家/护卫/探路

    // 仓库科技没升完之前不主动进攻（上面 ④ 的还手和 ⑤ 的祭司守卫照常）；
    // stock_advance 由 army_prepare() 里的仓库状态机在五个模块全升满时置 1
    if (!stock_advance) return;

    // ⑥ 摸到敌方建筑 -> 除祭司外全军拆家（祭司留在后面回血）
    //    同样只看队伍跟前的目标，不然会隔着大半张地图去啃对面的老家
    bool in_assault = false;
    for (const tagBuilding& building : info.enemy_buildings){
        if (near_party(building.BlockDR, building.BlockUR)){
            in_assault = true;
            break;
        }
    }
    if (in_assault){
        pinpoint_enemy_siege(leader);
        // 拆家也一样集火：所有人先拆同一座，拆掉再换下一座
        static int focus_b = -1;
        bool focus_ok = false;
        for (const tagBuilding& b : info.enemy_buildings){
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
                if (!near_party(b.BlockDR, b.BlockUR)) continue;
                double dis = find_distance(from_x, from_y, b.BlockDR, b.BlockUR);
                if (focus_b == -1 || dis < best_dis){
                    focus_b = b.SN;
                    best_dis = dis;
                }
            }
        }
        if (focus_b != -1){
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_PRIEST) continue;
                if (army.NowState != HUMAN_STATE_IDLE) continue;
                ai.HumanAction(army.SN, focus_b);   // 所有人同一个建筑
            }
        }
        return;
    }

    // ⑦ 脱战：其他兵种跟着队长，站成一个半径 10 的护卫圈（人多了就再围一圈）
    if (leader){
        const int dx8[8] = { 1,  1,  0, -1, -1, -1,  0,  1};
        const int dy8[8] = { 0,  1,  1,  1,  0, -1, -1, -1};
        int idx = 0;
        for (tagArmy& army : info.armies){
            if (&army == leader) continue;          // 队长自己不用跟
            if (army.Sort == AT_PRIEST) continue;   // 祭司留在家，不跟队
            if (army.NowState != HUMAN_STATE_IDLE){ idx++; continue; }
            int r = int(EXPLORE_RADIUS) - (idx / 8) * 3;         // 第几圈就往里缩几格
            if (r < 1) r = 1;
            int tx = safe(leader->BlockDR + dx8[idx % 8] * r);
            int ty = safe(leader->BlockUR + dy8[idx % 8] * r);
            idx++;
            // 这里也**不再检查目标格是否探索过**：以前未探索格一律判 false，
            // 队友就永远不跟随、只有队长一个人在跑。绕路交给引擎寻路。
            if (find_distance(army.BlockDR, army.BlockUR, tx, ty) < 5) continue;   // 已经到位
            ai.HumanMove(army.SN, (tx + 0.5) * 35.5, (ty + 0.5) * 35.5);          // 走格中心，避免卡在两格交界
        }
    }

    // ⑧ 队长（弓兵，视野高）探路：
    //    · 候选目标 = 四个地图角点 + 所有已知资源点（树木、矿石、浆果、猎物…）。
    //      资源本身就是合法目的地，不要求那一格是"空地"；
    //    · 不再检查沿途"这格见过没有"，也不自己算绕路：目标格直接丢给引擎的 A*，
    //      引擎手上有完整地形，怎么绕由它决定；
    //    · 不做"到点"判定：队长块坐标连续 STAY_LIMIT 帧没变化（走到了 / 被挡住 / 没路）
    //      就认为这个目标结束，换下一个；
    //    · 一旦 ②' 锁定了 dd（看到敌方建筑/军队），探路立即结束，队长只朝 dd 走。
    if (leader){
        static int tgt_x = -1, tgt_y = -1;      // 当前目标格
        static int stay_cnt = 0;                // 队长在原地待了多少帧
        static int last_bx = -1, last_by = -1;  // 上一帧队长所在格
        static std::set<int> failed;            // 最近去不成的目标，避免来回抖
        const int STAY_LIMIT = 40;              // 连续这么多帧没挪窝就换目标

        int bx = leader->BlockDR;
        int by = leader->BlockUR;
        if (bx == last_bx && by == last_by){
            stay_cnt++;
        }else{
            stay_cnt = 0;
            last_bx = bx;
            last_by = by;
        }

        if (dd_x >= 0){
            // ★ 目标已锁定：探路结束，队长只朝 dd 走。
            //   走到了 / 被挡住了都表现为"站着不动"，隔 STAY_LIMIT 帧再下一次指令，
            //   让引擎重新算一条路（可能绕过去了，也可能就是过不去）。
            if (tgt_x != dd_x || tgt_y != dd_y){
                tgt_x = dd_x;
                tgt_y = dd_y;
                stay_cnt = 0;
                ai.DebugText("队长压向最终目标: " + QString::number(dd_x) + "," + QString::number(dd_y));
                ai.HumanMove(leader->SN, (dd_x + 0.5) * 35.5, (dd_y + 0.5) * 35.5);
            }else if (stay_cnt >= STAY_LIMIT){
                stay_cnt = 0;
                ai.HumanMove(leader->SN, (dd_x + 0.5) * 35.5, (dd_y + 0.5) * 35.5);
            }
        }
        else if (tgt_x < 0 || stay_cnt >= STAY_LIMIT){
            // 人没到就放弃了 -> 记下来，别下一帧又挑回同一个点
            if (tgt_x >= 0 && find_distance(bx, by, tgt_x, tgt_y) > 3){
                failed.insert(tgt_x * 1000 + tgt_y);
            }
            if (failed.size() > 32) failed.clear();   // 卡太久就重新放开所有目标

            // —— 选下一个目标 ——
            int best_x = -1, best_y = -1;
            double best_score = -1e18;
            double to_aim = find_distance(bx, by, aim_x, aim_y);
            auto consider = [&](int cx, int cy){
                if (cx < 0 || cy < 0 || cx >= MAP_L || cy >= MAP_U) return;
                if (cx == tgt_x && cy == tgt_y) return;          // 不原地打转
                if (failed.count(cx * 1000 + cy)) return;
                double d_me = find_distance(bx, by, cx, cy);
                if (d_me < 4) return;                            // 太近，去了也没意义
                // 越能朝 aim（敌方老家）推进越好，同时别舍近求远
                double score = (to_aim - find_distance(cx, cy, aim_x, aim_y)) * 2.0
                             - d_me * 0.5;
                if (score > best_score){
                    best_score = score;
                    best_x = cx;
                    best_y = cy;
                }
            };
            // 候选一：地图四个角（离 aim 最近的那个角会自然排在最前）
            const int vx[4] = {0, 0, MAP_L - 1, MAP_L - 1};
            const int vy[4] = {0, MAP_U - 1, 0, MAP_U - 1};
            for (int c = 0; c < 4; c++) consider(vx[c], vy[c]);
            // 候选二：所有已知资源点（树木、矿石、浆果、猎物…）
            for (tagResource& r : info.resources) consider(r.BlockDR, r.BlockUR);

            if (best_x < 0){
                failed.clear();                 // 全被拉黑了，清空重来
                tgt_x = tgt_y = -1;
            }else{
                tgt_x = best_x;
                tgt_y = best_y;
                stay_cnt = 0;
                ai.DebugText("队长去探路: " + QString::number(tgt_x) + "," + QString::number(tgt_y));
                ai.HumanMove(leader->SN, (tgt_x + 0.5) * 35.5, (tgt_y + 0.5) * 35.5);
            }
        }
    }
}

int fight = 0;
// 阶段管理函数
void manage(){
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
        if (count_building(BUILDING_COLLAGE) >= 1 && count_building2(BUILDING_SIEGE) < 1 && !buildFarmer.empty()){
            build(BUILDING_SIEGE, buildFarmer.back().BlockDR, buildFarmer.back().BlockUR, 3, 1, BUILD_SIEGE_WOOD);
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
    //DebugText(QString::number(center_x) + "," + QString::number(center_y));
    info = getInfo();
    mmap();
    record_enemy_contact();
    refreshFarmerList();
    manage();
    ai.CommitInstruction();

}
