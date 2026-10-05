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
enum stage{STAGE_FIRST, STAGE_SECOND, STAGE_THIRD};
stage now_stage = STAGE_FIRST;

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
// 防御函数
void defend(){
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
    // ② 军队：同样只遍历视野内的敌人；只在空闲时才下命令，避免打断已在执行的攻击 -- 优先进攻远程单位
    for (tagArmy& army : info.armies){
        if (army.NowState != HUMAN_STATE_IDLE) continue;
        if (army.Sort == AT_PRIEST && army.ConvertCooldown > 0) continue;   // 休整期不下转化令
        int target = -1;
        int best_d2 = 4;
        double best_score = 0;              // 祭司打分用
        for (const tagArmy& enemy : info.enemy_armies){
            const int dx = enemy.BlockDR - army.BlockDR;
            const int dy = enemy.BlockUR - army.BlockUR;
            const int d2 = dx * dx + dy * dy;
            if (army.Sort == AT_PRIEST){
                // 以祭司自身为圆心、卡转化射程，只在射程内选目标（保证祭司原地起手、不追出去）
                double dis = find_distance(army.BlockDR, army.BlockUR, enemy.BlockDR, enemy.BlockUR);
                if (dis > double(DIS_PRIEST)) continue;
                double score = -dis;
                if (enemy.WorkObjectSN == army.SN) score += 100;   // 正在打祭司的最优先
                if (is_enemy_ranged(enemy))        score += 30;    // 远程威胁次优先
                if (target == -1 || score > best_score){
                    target = enemy.SN;
                    best_score = score;
                }
            }else{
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
        }
        if (target != -1) ai.HumanAction(army.SN, target);
    }
    // ③ 祭司：在脱战的时候给各兵种回血（治疗允许移动，但目标必须落在箭塔保护圈内）
    static int priest_x = 0, priest_y = 0;
    if (info.enemy_armies.empty()){
        for (tagArmy& priest : info.armies){
            if (priest.Sort == AT_PRIEST && priest.NowState == HUMAN_STATE_IDLE){
                int heal_target = -1;
                double heal_score = 0;
                for (tagArmy& army : info.armies){
                    if (army.Sort == AT_PRIEST) continue;
                    if (army.Blood >= army.MaxBlood) continue;
                    if (!in_tower_cover(army.BlockDR, army.BlockUR, 7)) continue;   // 塔射程7 - 贴身1 = 6
                    double dis = find_distance(priest.BlockDR, priest.BlockUR, army.BlockDR, army.BlockUR);
                    double miss = 1.0 - double(army.Blood) / double(army.MaxBlood);
                    double score = miss * 10.0 - dis;                               // 越残、越近越优先
                    if (heal_target == -1 || score > heal_score){
                        heal_target = army.SN;
                        heal_score = score;
                    }
                }
                if (heal_target != -1) ai.HumanAction(priest.SN, heal_target);
                priest_x = priest.BlockDR;
                priest_y = priest.BlockUR;
                break;
            }
        }
    }
    // ④ 军队：在脱战的时候围着祭司
    if (info.enemy_armies.empty()){
        if (priest_x || priest_y){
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

    // 2. 目标点用细节坐标，先计算相关偏移
    double target_x = safe(base_x * 35.7);
    double target_y = safe(base_y * 35.7);

    for (tagArmy& army : info.armies){
        if (army.Sort == AT_PRIEST && army.NowState == HUMAN_STATE_IDLE){
            // 距离目标还远才移动，避免每帧重复下令
            if (find_distance(army.BlockDR, army.BlockUR, base_x, base_y) > 1.0){
                ai.HumanMove(army.SN, target_x, target_y);
            }
            break;
        }
    }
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
    // 最终阶段，有就造吧
    if (now_stage == STAGE_THIRD){
        if (int(info.Human_Num) < info.Human_MaxNum){
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_RANGE){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent>= 100) && info.Meat >= BUILDING_RANGE_CREATE_COMPOSITE_BOWMAN_FOOD && info.Gold >= BUILDING_RANGE_CREATE_COMPOSITE_BOWMAN_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_RANGE_CREATE_COMPOSITE_BOWMAN);
                    }
                }
                if (building.Type == BUILDING_STABLE){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent>= 100) && info.Meat >= BUILDING_STABLE_CREATE_CAVALRY_FOOD && info.Gold >= BUILDING_STABLE_CREATE_CAVALRY_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_STABLE_CREATE_CAVALRY);
                    }
                }
                if (building.Type == BUILDING_ARMYCAMP){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent>= 100) && info.Meat >= BUILDING_ARMYCAMP_CREATE_BROADSWORD_FOOD && info.Gold >= BUILDING_ARMYCAMP_CREATE_BROADSWORD_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_ARMYCAMP_CREATE_BROADSWORD);
                    }
                }
                if (building.Type == BUILDING_RANGE){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent>= 100) && info.Meat >= BUILDING_RANGE_CREATE_CHARIOT_ARCHER_FOOD && info.Wood >= BUILDING_RANGE_CREATE_CHARIOT_ARCHER_WOOD){
                        ai.BuildingAction(building.SN, BUILDING_RANGE_CREATE_CHARIOT_ARCHER);
                    }
                }
                if (building.Type == BUILDING_STABLE){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent>= 100) && info.Meat >= BUILDING_STABLE_CREATE_CHARIOT_FOOD && info.Wood >= BUILDING_STABLE_CREATE_CHARIOT_WOOD){
                        ai.BuildingAction(building.SN, BUILDING_STABLE_CREATE_CHARIOT);
                    }
                }
                if (building.Type == BUILDING_COLLAGE){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent>= 100) && info.Meat >= BUILDING_COLLAGE_CREATE_HOPLITE_FOOD && info.Gold >= BUILDING_COLLAGE_CREATE_HOPLITE_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_COLLAGE_CREATE_HOPLITE);
                    }
                }
            }

        }
        for (tagBuilding& building : info.buildings){
            if (building.Type == BUILDING_STOCK){
                if (building.ProjectPercent <= 0 || building.ProjectPercent >= 100){
                    ai.BuildingAction(building.SN, BUILDING_STOCK_UPGRADE_DEFENSE_INFANTRY);
                    break;
                }
                if (building.ProjectPercent <= 0 || building.ProjectPercent >= 100){
                    ai.BuildingAction(building.SN, BUILDING_STOCK_UPGRADE_DEFENSE_ARCHER);
                    break;
                }
                if (building.ProjectPercent <= 0 || building.ProjectPercent >= 100){
                    ai.BuildingAction(building.SN, BUILDING_STOCK_UPGRADE_DEFENSE_RIDER);
                    break;
                }
            }
        }
    }
}

// 波次检测
void detect_wave(){
    // 第三波特有的兵种：投石车、四马战车、骑兵，前两波不会出现，
    // 一旦在视野里看到它们，说明第三波的兵已经来了
    static bool third_wave_came = false;
    if (!third_wave_came){
        for (tagArmy& enemy : info.enemy_armies){
            if (enemy.Sort == AT_STONE_THROWER || enemy.Sort == AT_CHARIOT || enemy.Sort == AT_CAVALRY){
                third_wave_came = true;
                ai.DebugText("第三波来了");
                break;
            }
        }
    }
    // 第三波来过，且当前处于脱战状态（视野里已经没有敌人），
    // 说明第三波的兵已经被全部打死，第三波结束，进入第三阶段
    if (third_wave_came && info.enemy_armies.empty()){
        ai.DebugText("第三波结束，进入第三阶段");
        now_stage = STAGE_THIRD;
    }
}

// 进攻
void attack(){
    // 探索的时候由祭司作为主c，其他兵种围绕在他旁边，半径为10
    // 脱战时祭司回血，进攻时其他兵一起上
    // 探索的思路类似深度优先，但是以市镇中心作为起点，猜测市镇中心中心对称的地方为最终目的地

    // ① 找祭司（留守家里回血）和探路队长（骑兵优先：跑得快、能扛）
    tagArmy* priest = nullptr;
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_PRIEST){
            priest = &army;
            priest_SN = army.SN;
            break;
        }
    }
    tagArmy* leader = nullptr;
    const int LEADER_SORT[3] = {AT_CAVALRY, AT_CHARIOT, AT_SCOUT};   // 骑兵 -> 四马战车 -> 侦察兵
    for (int i = 0; i < 3 && leader == nullptr; i++){
        for (tagArmy& army : info.armies){
            if (army.Sort == LEADER_SORT[i]){
                leader = &army;
                break;
            }
        }
    }
    if (leader == nullptr) leader = priest;      // 还没出骑兵，只能先让祭司顶一下

    // 该格子能不能走：草原/浅滩，且没有建筑、资源挡路（我方单位允许借过）
    auto walkable = [](int x, int y)->bool{
        int t = (*info.theMap)[x][y].type;
        if (t != MAPPATTERN_GRASS && t != MAPPATTERN_SHOAL) return false;
        if (my_map[x][y] >= 100 && my_map[x][y] < 300)   return false;
        return true;
    };

    // ② 最终目的地：猜敌方市镇中心在我方市镇中心关于地图中心的对称点上
    static int aim_x = -1, aim_y = -1;
    if (aim_x < 0){
        aim_x = safe(MAP_L - 1 - center_x);
        aim_y = safe(MAP_U - 1 - center_y);
    }

    // ③ 交战线：enemy_armies 带着一段时间的"见过就算看得见"记忆，
    //    所以不能"有敌人就全军出击"，只有敌人真的凑到队长跟前才算进攻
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

    // ④ 打起来了 -> 其他兵种一起上，祭司在射程内负责转化
    if (in_battle){
        for (tagArmy& army : info.armies){
            if (army.NowState != HUMAN_STATE_IDLE) continue;
            if (army.Sort == AT_PRIEST && army.ConvertCooldown > 0) continue;   // 休整期不下转化令
            int target = -1;
            double best_score = 0;
            if (army.Sort == AT_PRIEST){
                // 祭司：以自身为圆心卡转化射程，优先转化正在打自己的、其次是远程敌人
                for (const tagArmy& enemy : info.enemy_armies){
                    double dis = find_distance(army.BlockDR, army.BlockUR, enemy.BlockDR, enemy.BlockUR);
                    if (dis > double(DIS_PRIEST)) continue;
                    double score = -dis;
                    if (enemy.WorkObjectSN == army.SN) score += 100;
                    if (is_enemy_ranged(enemy))        score += 30;
                    if (target == -1 || score > best_score){
                        target = enemy.SN;
                        best_score = score;
                    }
                }
            }else{
                // 其它兵种：只打凑上来的那批，优先进攻正在打祭司的，其次远程，最后最近的
                for (const tagArmy& enemy : info.enemy_armies){
                    if (!near_party(enemy.BlockDR, enemy.BlockUR)) continue;
                    const int dx = enemy.BlockDR - army.BlockDR;
                    const int dy = enemy.BlockUR - army.BlockUR;
                    double score = -double(dx * dx + dy * dy);
                    if (enemy.WorkObjectSN == priest_SN) score += 200;   // 谁打主c先打谁
                    if (is_enemy_ranged(enemy))          score += 50;
                    if (target == -1 || score > best_score){
                        target = enemy.SN;
                        best_score = score;
                    }
                }
            }
            if (target != -1) ai.HumanAction(army.SN, target);
        }
        return;
    }

    // ⑤ 脱战：祭司待在家里（离家远就先走回去），到家后给身边残血的队友回血
    if (priest && priest->NowState == HUMAN_STATE_IDLE){
        int hx = safe_x, hy = safe_y;      // 家：dodge() 算出来的两塔之间安全点
        if (hx <= 0 && hy <= 0){ hx = center_x; hy = center_y; }
        if (!walkable(hx, hy)){            // 家那格被建筑占着，就找旁边的空地
            bool found = false;
            for (int r = 1; r <= 4 && !found; r++){
                for (int dx = -r; dx <= r && !found; dx++){
                    for (int dy = -r; dy <= r; dy++){
                        if (abs(dx) != r && abs(dy) != r) continue;
                        int tx = safe(hx + dx), ty = safe(hy + dy);
                        if (walkable(tx, ty)){ hx = tx; hy = ty; found = true; break; }
                    }
                }
            }
        }
        if (find_distance(priest->BlockDR, priest->BlockUR, hx, hy) > 4){
            ai.HumanMove(priest->SN, (hx + 0.5) * 35.5, (hy + 0.5) * 35.5);   // 回家
        }else{
            int heal_target = -1;
            double heal_score = 0;
            for (tagArmy& army : info.armies){
                if (army.Sort == AT_PRIEST) continue;
                if (army.Blood >= army.MaxBlood) continue;
                double dis = find_distance(priest->BlockDR, priest->BlockUR, army.BlockDR, army.BlockUR);
                if (dis > double(DIS_PRIEST)) continue;
                double miss = 1.0 - double(army.Blood) / double(army.MaxBlood);
                double score = miss * 10.0 - dis;                    // 越残、越近越优先
                if (heal_target == -1 || score > heal_score){
                    heal_target = army.SN;
                    heal_score = score;
                }
            }
            if (heal_target != -1) ai.HumanAction(priest->SN, heal_target);
        }
    }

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
        for (tagArmy& army : info.armies){
            if (army.Sort == AT_PRIEST) continue;
            if (army.NowState != HUMAN_STATE_IDLE) continue;
            int target = -1;
            double best_dis = 0;
            for (const tagBuilding& building : info.enemy_buildings){
                double dis = find_distance(army.BlockDR, army.BlockUR, building.BlockDR, building.BlockUR);
                if (target == -1 || dis < best_dis){
                    target = building.SN;
                    best_dis = dis;
                }
            }
            if (target != -1) ai.HumanAction(army.SN, target);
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
            if (!walkable(tx, ty)) continue;                      // 站位不可用就不挤过去
            if (find_distance(army.BlockDR, army.BlockUR, tx, ty) < 5) continue;   // 已经到位
            ai.HumanMove(army.SN, (tx + 0.5) * 35.5, (ty + 0.5) * 35.5);          // 走格中心，避免卡在两格交界
        }
    }

    // ⑧ 队长（骑兵）探路：一段一段朝目的地走，每段先定落脚点再直接过去（步长拉长，不逐格挪）。
    //    目标点默认就是市镇中心的中心对称点（猜的敌方老家）；
    //    每走一段停下来等后面的队伍跟上，直线被挡住时才换个落脚点绕开。
    if (leader && leader->NowState == HUMAN_STATE_IDLE){
        static int wp_x = -1, wp_y = -1;      // 当前落脚点（<0 表示没有，直接奔目的地）
        static int wait_cnt = 0;              // 等队伍等了多少帧
        static int stuck = 0;                 // 连着多少帧没挪窝
        static int last_bx = -1, last_by = -1;
        const int STEP = 10;                  // 每段步长（格）
        const int GATHER_R = 16;              // 队友落在队长身后多远算掉队

        int bx = leader->BlockDR;
        int by = leader->BlockUR;
        if (bx == last_bx && by == last_by){
            stuck++;
        }else{
            stuck = 0;
            last_bx = bx;
            last_by = by;
        }

        // 两点之间是不是一路都能走（沿线采样，免得选到河对岸/林子那头的落脚点）
        auto line_ok = [&](int x0, int y0, int x1, int y1)->bool{
            int n = abs(x1 - x0);
            if (abs(y1 - y0) > n) n = abs(y1 - y0);
            if (n == 0) return walkable(x0, y0);
            for (int i = 0; i <= n; i++){
                int px = safe(x0 + (x1 - x0) * i / n);
                int py = safe(y0 + (y1 - y0) * i / n);
                if (!walkable(px, py)) return false;
            }
            return true;
        };

        bool at_aim = (abs(bx - aim_x) <= 2 && abs(by - aim_y) <= 2);
        bool at_wp  = (wp_x >= 0 && abs(bx - wp_x) <= 2 && abs(by - wp_y) <= 2);
        bool hold = false;                    // 队伍没跟上，先站着等
        bool pick_wp = false;
        if (at_aim){
            wp_x = wp_y = -1;                 // 到目的地了，原地等敌人
        }else if (wp_x < 0 || at_wp){
            int behind = 0;                   // 有多少队友还掉在后面
            for (tagArmy& army : info.armies){
                if (&army == leader) continue;
                if (army.Sort == AT_PRIEST) continue;
                if (find_distance(army.BlockDR, army.BlockUR, bx, by) > GATHER_R) behind++;
            }
            if (behind > 0 && wait_cnt < 60){
                hold = true;                  // 等队伍跟上（最多等 60 帧，免得被卡住的兵拖死）
                wait_cnt++;
            }else{
                wait_cnt = 0;
                pick_wp = true;               // 队伍齐了，定下一段的落脚点
            }
        }else if (stuck > 30){
            pick_wp = true;                   // 直线撞死了 -> 换个落脚点绕过去
            stuck = 0;
        }
        // 在朝目的地的方向上定落脚点（顺手把挡路的绕开）
        if (pick_wp){
            double vx = double(aim_x - bx), vy = double(aim_y - by);
            double vlen = sqrt(vx * vx + vy * vy);
            if (vlen > 0.001){ vx /= vlen; vy /= vlen; }
            const double ANG[13] = {0, 15, -15, 30, -30, 45, -45, 60, -60, 90, -90, 135, -135};
            int cand_x = -1, cand_y = -1;
            double best_dis = 0;
            for (int a = 0; a < 13; a++){
                double rad = ANG[a] * 3.14159265 / 180.0;
                double dx = vx * cos(rad) - vy * sin(rad);
                double dy = vx * sin(rad) + vy * cos(rad);
                int tx = safe(bx + int(dx * STEP));
                int ty = safe(by + int(dy * STEP));
                if (!line_ok(bx, by, tx, ty)) continue;
                double dis = find_distance(tx, ty, aim_x, aim_y);
                if (cand_x < 0 || dis < best_dis){
                    cand_x = tx;
                    cand_y = ty;
                    best_dis = dis;
                }
            }
            if (cand_x < 0){                      // 附近实在没处绕：先挪一小步离开死角
                for (int r = 2; r <= 4 && cand_x < 0; r++){
                    for (int ddx = -r; ddx <= r && cand_x < 0; ddx++){
                        for (int ddy = -r; ddy <= r; ddy++){
                            if (abs(ddx) != r && abs(ddy) != r) continue;
                            int tx = safe(bx + ddx), ty = safe(by + ddy);
                            if (!walkable(tx, ty)) continue;
                            cand_x = tx;
                            cand_y = ty;
                            break;
                        }
                    }
                }
            }
            wp_x = cand_x;
            wp_y = cand_y;
            stuck = 0;
        }

        if (!hold){
            int go_x = (wp_x >= 0) ? wp_x : aim_x;
            int go_y = (wp_y >= 0) ? wp_y : aim_y;
            if (!(abs(bx - go_x) <= 1 && abs(by - go_y) <= 1)){
                ai.HumanMove(leader->SN, (go_x + 0.5) * 35.5, (go_y + 0.5) * 35.5);
            }
        }
    }
}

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
            collect_fruit(6);
            cut_tree(3);
            hunt_gazelle(farmer_num - 9);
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
                    farm(6+k);
                }else{
                    collect_fruit(6+k);
                }
                cut_tree(5 + k*2/3);
                dig_gold(2);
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
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_MARKET_CRAFT_UPGRADE_FOOD && info.Wood >= BUILDING_MARKET_CRAFT_UPGRADE_WOOD){
                        ai.BuildingAction(building.SN, BUILDING_MARKET_CRAFT_UPGRADE);
                    }
                }
            }
        }
        // 靶场升级复合弓兵,调研升级,兵营升级阔剑兵
        for (tagBuilding& building : info.buildings){
            if (building.Type == BUILDING_RANGE && (building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_RANGE_UPGRADE_COMPOSITE_BOW_FOOD && info.Wood >= BUILDING_RANGE_UPGRADE_COMPOSITE_BOW_WOOD){
                ai.BuildingAction(building.SN, BUILDING_RANGE_UPGRADE_COMPOSITE_BOW);
            }
        }
        if (composite_bowman_count_ >= 2){
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_ARMYCAMP){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_ARMYCAMP_UPGRADE_BROADSWORD_FOOD && info.Gold >= BUILDING_ARMYCAMP_UPGRADE_BROADSWORD_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_ARMYCAMP_UPGRADE_BROADSWORD);
                    }
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_ARMYCAMP_RESEARCH_LOGISTICS_FOOD && info.Gold >= BUILDING_ARMYCAMP_RESEARCH_LOGISTICS_GOLD){
                        ai.BuildingAction(building.SN, BUILDING_ARMYCAMP_RESEARCH_LOGISTICS);
                    }
                }
                if (building.Type == BUILDING_MARKET){
                    if ((building.ProjectPercent <= 0 || building.ProjectPercent >= 100) && info.Meat >= BUILDING_MARKET_WHEEL_UPGRADE_FOOD && info.Wood >= BUILDING_MARKET_WHEEL_UPGRADE_WOOD){
                        ai.BuildingAction(building.SN, BUILDING_MARKET_WHEEL_UPGRADE);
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
        int farmer_num = int(info.farmers.size()) - 1;
        if (farmer_num >= 20){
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
                farm(6+k);
            }else{
                collect_fruit(6+k);
            }
            cut_tree(5 + k*2/3);
            dig_gold(2);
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
            attack();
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
    refreshFarmerList();
    manage();
    ai.CommitInstruction();

}
