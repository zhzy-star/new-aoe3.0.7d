//骑兵骗敌的执行还不完善
//当对面被清空，之后运输的策略未改善
//金矿还没开始开采
#include "UsrAI.h"
#include<set>
#include <iostream>
#include<unordered_map>
using namespace std;
tagGame tagUsrGame;
ins UsrIns;
tagInfo info;
std::vector<tagFarmer>idleFarmer;               // 存储闲置的农民
std::vector<tagFarmer>huntingFarmer;            // 存储捕猎的农民
std::vector<tagFarmer>cuttingFarmer;            // 存储砍树的农民
std::vector<tagFarmer>buildingFarmer;           // 存储建造的农民
std::vector<tagFarmer>stoneFarmer;              // 存储采石的农民
std::vector<tagFarmer>goldFarmer;               // 存储金矿的农民
std::vector<tagFarmer>boatFarmer;              // 存储上船的农民
std::vector<tagFarmer>landFarmer;              // 存储登陆的农民
std::vector<tagFarmer>idleboat;                 // 存储闲置的船
std::vector<tagFarmer>fishingboat;              // 存储打鱼的船
std::vector<tagFarmer>sailingboat;              // 存储探索的船
std::vector<tagArmy>fightingboat;                  // 存储战船
int mmap[150][150] = {0};
int mymap[150][150] = {0};
int seamap[150][150] = {0}; // 海岸线地图
int begin_x[20] = {0}, begin_y[20] = {0};
//建筑坐标记录
int home_x, home_y;
int dock_x, dock_y;
int x_aim, y_aim;
int x_aim2, y_aim2;
int band_x, band_y;
int fband_x, fband_y;
int gold_x, gold_y;
int stage;
int center_x = 0, center_y = 0;
int find_land = 0, find_gold = 0;
double ab_x = 0, ab_y = 0;
//计数记录
int home_num = 0, stock_num = 0, dock_num = 0, farm_num = 0, stable_num = 0, range_num = 0;
int farmer_num = 0, army_num = 0, boat_num = 0, fight_num = 0, transport_num = 0;
int home_aim;
int farmer_aim, army_aim, boat_aim, fight_aim, transport_aim = 0, farm_aim = 0;
int farmer_wood = 0, farmer_meat = 0, farmer_stone = 0, farmer_build = 0;
int farm_flag = 0;
int dock_document[100005]={0}, building_document[100005]={0};
int fight_flag = 0, advance_wood = 0;
int land_army = 0;
int ww[100005] = {0};
UsrAI ai;
int safe(int x){
    if (x >= 128){
        return 127;
    }else if (x < 0){
        return 0;
    }else{
        return x;
    }
}
void myland(){
    memset(mymap, 0 ,sizeof(mymap));
    for (int i = 0; i < 128; i++){
        for (int j = 0; j < 128; j++){
            if ((*info.theMap)[i][j].type == MAPPATTERN_GRASS || (*info.theMap)[i][j].type == MAPPATTERN_OCEAN){
                mymap[i][j] = 1;
            }else{
                mymap[i][j] = 0;
            }
        }
    }
}

// 生成-5到+5之间的随机整数
int getRandomNumber() {
    // 设置随机数种子（只需在程序中执行一次）
    static bool seeded = false;
    if (!seeded) {
        srand(time(0));  // 用当前时间作为种子，确保每次运行结果不同
        seeded = true;
    }

    // 生成0-10的随机数，再减5得到-5到+5
    return rand() % 11 - 5;  // rand()%11生成0-10，减5后范围为-5到5
}

//防止有人一直卡住
void walk(){
//    for (tagFarmer& farmer : info.farmers){
//        if (farmer.NowState == 0 || farmer.NowState == 1){
//            if (ww[farmer.SN] == int(farmer.DR)){
//                double xx = farmer.DR + getRandomNumber()*10, yy = farmer.UR + getRandomNumber()*10;
//                ai.HumanMove(farmer.SN, xx, yy);
//                break;
//            }else{
//                ww[farmer.SN] = int(farmer.DR);
//            }
//        }
//    }
}

// 辅助函数：计算两点之间的曼哈顿距离
int mdistance(int x1, int y1, int x2, int y2) {
    return abs(x1 - x2) + abs(y1 - y2);
}

//判断所在区域
int check_land(int x, int y){
    int flag = 0;
    for (int i = x-3; i <= x+3; i++){
        for (int j = y-3; j <= y+3; j++){
            if (mymap[safe(i)][safe(j)] == 1){
                flag = 1;
                break;
            }
        }
    }
    return flag;
}


void seaBank(){
    memset(seamap, 0, sizeof(seamap));
    for (int i = 0; i < 128; i++){
        for (int j = 0; j < 128; j++){
            if ((*info.theMap)[i][j].type == MAPPATTERN_OCEAN){
                if ((*info.theMap)[safe(i+1)][j].type == MAPPATTERN_GRASS || (*info.theMap)[i][safe(j+1)].type == MAPPATTERN_GRASS
                   || (*info.theMap)[i][safe(j-1)].type == MAPPATTERN_GRASS || seamap[safe(i-1)][j] == MAPPATTERN_GRASS) {
                    seamap[i][j] = -2;
                }else{
                    seamap[i][j] = -1;
                }
            }
            if ((*info.theMap)[i][j].type == MAPPATTERN_GRASS){
                if ((*info.theMap)[safe(i+1)][j].type == MAPPATTERN_GRASS || (*info.theMap)[i][safe(j+1)].type == MAPPATTERN_GRASS
                   || (*info.theMap)[i][safe(j-1)].type == MAPPATTERN_GRASS || seamap[safe(i-1)][j] == MAPPATTERN_GRASS) {
                    seamap[i][j] = -5;
                }else{
                    seamap[i][j] = -3;
                }
            }
            if ((*info.theMap)[i][j].type == MAPPATTERN_UNKNOWN){
                seamap[i][j] = -4;
            }
        }
    }//-1表示海洋、-2表示海岸线、-3表示陆地、-4表示未探索、-5表示沿海陆地
}
bool isOcean(int x, int y) {
    if ((seamap[x][y] == -1 || seamap[x][y] == -2) && (x>0 && x<128 && y>0 && y<128)) { return true ;}
    else { return false; }
}
void mark(){ // 标记函数，建立地图
    memset(mmap, 0, sizeof(mmap)); // 清空地图
    int t = 1, s; // t表示占地大小(t*t) s表示类型
// s>=10 表示建筑
// s=10 暂定s=10表示没用的建筑 s=11 表示船坞 s=12 表示农田
// s=1 表示建筑 s=7 表示人
// s=2 表示树 s=3 表示石头 s=8 表示金矿
// s=4 表示羊 s=5 表示大象 s=6 表示渔场
// s=-1 表示占用地区，但是不是目标坐标
// s=-10 表示未被探索区域
    for (int i = 0; i < 128; i++){
        for (int j = 0; j < 128; j++){
            if ((*info.theMap)[i][j].type == MAPPATTERN_UNKNOWN){
                mmap[i][j] = -10;
            }
        }
    }
    for (tagBuilding& building : info.buildings){
        s = 10;
        if (building.Type == BUILDING_HOME || building.Type == BUILDING_ARROWTOWER){
            t = 2;
        }else{
            t = 3;
        }
        if (building.Type == BUILDING_DOCK){
            t = 2;
            s = 11;
        }
        for (int i = 0; i < t; i++){
            for (int j = 0; j < t; j++){
                if (i == 0 && j == 0){
                    mmap[building.BlockDR + i][building.BlockUR + j] = s;
                }else{
                    mmap[building.BlockDR + i][building.BlockUR + j] = -1;
                }
            }
        }
    }
    for (tagResource& resource : info.resources){
        s = 0;
        switch (resource.Type) {
        case RESOURCE_TREE: s = 2; break;
        case RESOURCE_GAZELLE: s = 4; break;
        case RESOURCE_ELEPHANT: s = 5; break;
        case RESOURCE_FISH: s = 6; break;
        case RESOURCE_GOLD: s = 8; break;
        case RESOURCE_STONE: s = 3; break;
        default: continue;
        }
        mmap[resource.BlockDR][resource.BlockUR] = s;
    }
    for (tagFarmer& farmer : info.farmers){
        mmap[farmer.BlockDR][farmer.BlockUR] = 7;
    }
    for (tagArmy& army : info.armies){
        mmap[army.BlockDR][army.BlockUR] = 7;
    }
}
//管理农民列表
void clearFarmerLists() {
    idleFarmer.clear();
    huntingFarmer.clear();
    cuttingFarmer.clear();
    buildingFarmer.clear();
    stoneFarmer.clear();
    goldFarmer.clear();
    boatFarmer.clear();
    landFarmer.clear();
    idleboat.clear();
    fishingboat.clear();
    sailingboat.clear();
    fightingboat.clear();
}
void assign(){
    std::map<int,int>SN_to_Sort;
    clearFarmerLists(); // 先清空所有列表，避免累积旧数据
    for(tagArmy& army : info.armies){
        if (army.Sort == AT_SHIP){
            fightingboat.push_back(army);
        }
    }
    for(tagResource myResource :info.resources){
        SN_to_Sort[myResource.SN] =myResource.Type;}
    for(tagFarmer myFarmer : info.farmers) {
        if(check_land(myFarmer.BlockDR, myFarmer.BlockUR) == 0 && myFarmer.FarmerSort == 0) {
            landFarmer.push_back(myFarmer);
        }else if (myFarmer.FarmerSort == 0 && myFarmer.NowState == HUMAN_STATE_IDLE ){
            idleFarmer.push_back(myFarmer);
        }else if (myFarmer.FarmerSort == 0 && myFarmer.NowState == HUMAN_STATE_WORKING){
            int Type = SN_to_Sort[myFarmer.WorkObjectSN];
            // 状态对应
            if(Type == RESOURCE_TREE) cuttingFarmer.push_back(myFarmer);
            if(Type == RESOURCE_GAZELLE) huntingFarmer.push_back(myFarmer);
            if(Type == RESOURCE_STONE) stoneFarmer.push_back(myFarmer);
            if(Type == RESOURCE_GOLD) goldFarmer.push_back(myFarmer);
            if(Type == BUILDING_HOME || Type == BUILDING_DOCK || Type == BUILDING_ARMYCAMP || Type == BUILDING_MARKET
              || Type == BUILDING_FARM || Type == BUILDING_GRANARY || Type == BUILDING_RANGE || Type == BUILDING_STABLE) buildingFarmer.push_back(myFarmer);
            if(Type == BUILDING_FARM) huntingFarmer.push_back(myFarmer);
      }
        if (myFarmer.FarmerSort == 2){
            if (myFarmer.NowState == 0){idleboat.push_back(myFarmer);}
            if (myFarmer.NowState == 1){sailingboat.push_back(myFarmer);}
            if (myFarmer.NowState == 2){fishingboat.push_back(myFarmer);}
        }
    }
}
// 在(a,b)处寻找s类型的资源/建筑，且距离最近，引用返回目标单位的SN
int distance(int a, int b, int& x, int& y, int s, int f){
    int t;
    long long d;
    long long Min;
    int flag = 0;
    if (f == 1){
        for (tagResource& resource : info.resources){
            int i = resource.BlockDR, j = resource.BlockUR;
            if (mmap[i][j] == s){
                d = (a-i)*(a-i) + (b-j)*(b-j);
                if (!flag || d < Min){
                    Min = d;
                    flag = 1;
                    x = resource.BlockDR;
                    y = resource.BlockUR;
                    t = resource.SN;
                }
            }
        }
    }
    if (f == 2){
        for (tagBuilding& building : info.buildings){
            int i = building.BlockDR, j = building.BlockUR;
            if (mmap[i][j] == s){
                d = (a-i)*(a-i) + (b-j)*(b-j);
                if (!flag || d < Min){
                    Min = d;
                    flag = 1;
                    x = building.BlockDR;
                    y = building.BlockUR;
                    t = building.SN;
                }
            }
        }
    }
    if (f == 3){
        for (int i = 0; i < 128; i++){
            for (int j = 0; j < 128; j++){
                if (seamap[i][j] == s && mmap[i][j] == 0){
                    d = (a-i)*(a-i) + (b-j)*(b-j);
                    if (!flag || d < Min){
                        Min = d;
                        flag = 1;
                        x = i;
                        y = j;
                        t = 1;
                    }
                }
            }
        }
    }
// f=1表示资源，f=2表示建筑, f=3表示寻找地形
    return t;
}
//辅助函数，寻找最远的船坞
int farther(int a, int b, int& x, int& y, int s){
    int t;
    long long d;
    long long Max = 0;
    for (tagResource& resource : info.resources){
        int i = resource.BlockDR, j = resource.BlockUR;
        if (mmap[i][j] == s){
            d = (a-i)*(a-i) + (b-j)*(b-j);
            if (d > Max){
                Max = d;
                x = resource.BlockDR;
                y = resource.BlockUR;
                t = resource.SN;
            }
        }
    }
    return t;
}
//工具函数，计算某种东西的个数
int counting(int dd,int type){
    int count = 0;
    // dd=1表示建筑，2表示资源
    if (dd == 1){
        for (tagBuilding& building : info.buildings){
            if (building.Type == type){
                count++;
            }
        }
    }else if(dd == 2){
        for (tagResource& resource : info.resources){
            if (resource.Type == type){
                count++;
            }
        }
    }else{
        count = 0;
    }
    return count;
}
// 从(x0,y0)这个地方开始查找k*k的空地，通过引用返回空地左下角坐标x,y
int find_block(int a, int b, int& x, int& y, int k) {
    int i,ii,j,jj;
    for (int t = 0; t < 40; t++){
        int dd = 0;
        for (; dd < 4; dd++){
            if (dd == 0){
                i = max(0, a - t);
                ii = min(128 - k, a + t);
                j = max(0, b - t);
                jj = j;
            }
            if (dd == 1){
                i = min(128 - k, a + t);
                ii = i;
                j = max(0, b - t);
                jj = min(128 - k, b + t);
            }
            if (dd == 2){
                i = max(0, a - t);
                ii = min(128 - k, a + t);
                j = min(128 - k, b + t);
                jj = j;
            }
            if (dd == 3){
                i = max(0, a - t);
                ii = i;
                j = max(0, b - t);
                jj = min(128 - k, b + t);
            }
            for (; i <= ii; i++) {
                for (; j <= jj; j++) {
                    if (i + k + 2 < 128 && j + k + 2 < 128) {
                        int flag = 0;
                        int height = (*info.theMap)[i][j].height;
                        for (int m = i; m <= i + k + 2 && flag == 0; m++) {
                            for (int n = j; n <= j + k + 2; n++){
                                if ((*info.theMap)[safe(m)][safe(n)].type != MAPPATTERN_GRASS){ // 检查四个位置是否都是陆地
                                    flag = -1;
                                    break;
                                }
                                if ((*info.theMap)[safe(m)][safe(n)].height != height){ // 检查是否为平地
                                    flag = -1;
                                    break;
                                }
                                if (mmap[safe(m)][safe(n)] != 0){ // 检查是否被占用
                                    flag = -1;
                                    break;
                                }
                            }
                        }
                        if (flag == 0){
                            //找到k*k的无人占据的陆地空地
                            x = i + 1;
                            y = j + 1;
                            //cout << "Find empty area: " << x << ", " << y << endl;
                            return 1; // 返回1表示成功找到
                        }
                    }
                }
            }
        }
    }

    return 0; // 返回0表示未找到合适的空地
}
//从市镇中心的四个方向寻找可以放下2*2的房屋组合
int find_home(int a, int b, int& x, int& y){
    int x0, y0;
    while (1){
        if (find_block(a-1, b+1, x0, y0, 4) || find_block(a+1, b-1, x0, y0, 4) || find_block(a-6, b-6, x0, y0, 4)){
            x = x0;
            y = y0;
            mmap[x0][y0] = 1;
            return 1;
        }else{
            a--;
            b--;
        }
    }
}
//为了船坞在渔场附近建造

//寻找向目标点移动的最佳路径（优先直线，遇阻绕行）
bool find_aim(int& x, int& y, int x_aim, int y_aim) {
    //动态调整步长（近距离走1格，远距离走2格）
    int dd = mdistance(x, y, x_aim, y_aim);
    int step = (dd <= 3) ? 1 : 2;

    int dx = 0, dy = 0;
    if (x < x_aim) dx = step;
    else if (x > x_aim) dx = -step;
    if (y < y_aim) dy = step;
    else if (y > y_aim) dy = -step;

    //优先沿直线移动（优先级：x方向→y方向→斜向）
    if (dx != 0 && (*info.theMap)[safe(x + dx)][y].type == MAPPATTERN_OCEAN) {
        x += dx;
        return true;
    }
    if (dy != 0 && (*info.theMap)[x][safe(y + dy)].type == MAPPATTERN_OCEAN) {
        y += dy;
        return true;
    }
    if (dx != 0 && dy != 0) {
        if ((*info.theMap)[safe(x + dx)][safe(y + dy)].type == MAPPATTERN_OCEAN) {
            x += dx;
            y += dy;
            return true;
        }
        if ((*info.theMap)[safe(x + dx)][safe(y - dy)].type == MAPPATTERN_OCEAN) {
            x += dx;
            y -= dy;
            return true;
        }
        if ((*info.theMap)[safe(x - dx)][safe(y + dy)].type == MAPPATTERN_OCEAN) {
            x -= dx;
            y += dy;
            return true;
        }
    }
    return false;
}

bool find_shore_block(int a, int b, int& x, int& y) {
    for (int i = a - 5; i < a + 5; i++) {
        for (int j = b - 5; j < b + 5; j++) {
            int flag = 0;
            for (int m = i; m < i + 2; m++){
                for (int n = j; n < j + 2; n++){
                    if (((*info.theMap)[safe(m)][safe(n)].type != MAPPATTERN_OCEAN || mmap[safe(m)][safe(n)] != 0)){
                        flag = -1;
                        break;
                    }
                }
            }
            if (flag == 0){
                for (int m = i - 1; m < i + 3; m++){
                    for (int n = j - 1; n < j + 3; n++){
                        if ((m-i)!=(n-j) && (*info.theMap)[safe(m)][safe(n)].type == MAPPATTERN_GRASS){
                            x = i;
                            y = j;
                            return 1;
                        }
                    }
                }
            }
        }
    }
    return 0;
}
//管理一系列的函数
void management(){
    dock_num = counting(1, BUILDING_DOCK);//船坞计数
    home_num = counting(1, BUILDING_HOME);//房子计数
    farm_num = counting(1, BUILDING_FARM);//农田计数
    stock_num = counting(1, BUILDING_STOCK);//仓库计数
    stable_num = counting(1, BUILDING_STABLE);//马厩计数
    range_num = counting(1, BUILDING_RANGE);//靶场计数
    farmer_num = idleFarmer.size() + buildingFarmer.size() + cuttingFarmer.size() + huntingFarmer.size() + stoneFarmer.size();
    int fishome = 0;
    for (tagResource& resource : info.resources){
        if (resource.Type == RESOURCE_FISH){
            fishome++;
        }
    }
    if (stage == 1){
      //房子关系计算
        fight_aim = 12;
        if (dock_num == 2){
           home_aim = 4;
        }else{
            home_aim = 2;
        }//阶段一: 规定房子的目标数量：前期两个，等到了船坞达到两个时就可以升级为四个
      //人船关系计算
        if (home_num >= 3 && fishome >= 3){
            boat_aim = 6;
        }else{
            boat_aim = 4;
        }
        if (boat_num >= 6){
            farmer_aim = 14;
        }else{
            farmer_aim = 8;
        }//造船＞造人
      //砍树和捕猎关系
        if (stock_num == 2){
            farmer_meat = 8;
            farmer_wood = farmer_num - farmer_meat;
        }else{
            farmer_meat = 0;
            farmer_wood = farmer_num - farmer_meat;
        }//砍树人口计划：一开始全部去砍树
    }else if (stage == 2){
      //房子关系计算
        home_aim = 10;
      //海军力量
        fight_aim = 12;
      //动态规划砍树和捕猎
        int hunt_flag = 0;
        for (tagResource& resource : info.resources){
            if (resource.Type == RESOURCE_GAZELLE){
                hunt_flag = 1;
                break;
            }
        }
        if (hunt_flag == 1){
            farmer_meat = 4;
            farmer_stone = 0;
            farmer_wood = farmer_num - farmer_meat;
        }else if (info.Stone <= 100){
            farmer_meat = farm_num;
            farmer_stone = 2;
            farmer_wood = farmer_num - farmer_meat - farmer_stone;
        }else{
            farmer_meat = farm_num;
            farmer_wood = farmer_num - farmer_meat - farmer_stone;
        }
        farm_aim = 4;
      //农民
        farmer_aim = 24;

    }else if (stage == 3){
      //军事力量
        transport_aim = 2;
        if (land_army == 0){
            transport_aim = 1;
        }else{
            transport_aim = 3;
        }
        home_aim = 12;
    }else if (stage == 4){

    }
    //关系式+目标人口改变
}

void stone(){
    if (stoneFarmer.size() < farmer_stone && idleFarmer.size()!=0){
        int a, b;
        ai.HumanAction(idleFarmer[idleFarmer.size()-1].SN, distance(idleFarmer[idleFarmer.size()-1].BlockDR, idleFarmer[idleFarmer.size()-1].BlockUR, a, b, 3, 1));
        stoneFarmer.push_back(idleFarmer[idleFarmer.size()-1]);
        idleFarmer.pop_back();
    }
}

void cut(){
    if ((info.farmers.size() < 12 || cuttingFarmer.size() < farmer_wood) && idleFarmer.size()!=0){
        int a, b;
        ai.HumanAction(idleFarmer[idleFarmer.size()-1].SN, distance(idleFarmer[idleFarmer.size()-1].BlockDR, idleFarmer[idleFarmer.size()-1].BlockUR, a, b, 2, 1));
        cuttingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);
        idleFarmer.pop_back();
    }
}

void hunt(){
    if (stock_num == 2){ //先造好建筑再说
        if (huntingFarmer.size() < farmer_meat && idleFarmer.size()!=0){
            int dd = -1;
            for (tagResource& resource : info.resources){
                if (resource.Type == RESOURCE_GAZELLE && resource.Blood > 0){
                    dd = resource.SN;
                    break;
                }
            }//寻找活体羚羊
            if (dd == -1){
                for (tagResource& resource : info.resources){
                    if (resource.Type == RESOURCE_GAZELLE && resource.Cnt > 0){
                        dd = resource.SN;
                        break;
                    }
                }
            }//如果没有活体羚羊，那就找尸体
            if (dd != -1){
                ai.HumanAction(idleFarmer[idleFarmer.size()-1].SN, dd);
                huntingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);
                idleFarmer.pop_back();
            }
        }
   }
}

void fish(){
    int fishome = 0;
    for (tagResource& resource : info.resources){
        if (resource.Type == RESOURCE_FISH){
            fishome++;
        }
    }
    //渔船探索代码2--渔场辅助探索法
       if (idleboat.size()!=0 && sailingboat.size() < 1){
           for (tagResource& resource : info.resources){
               if (resource.Type == RESOURCE_FISH && dock_document[resource.SN] == 0){
                   double xx = resource.DR, yy = resource.UR;
                   ai.HumanMove(idleboat[idleboat.size()-1].SN, xx, yy);
                   sailingboat.push_back(idleboat[idleboat.size()-1]);
                   idleboat.pop_back();
                   dock_document[resource.SN] = 1;//被探索过的渔场赋值1
                   break;
               }
           }
       }
    //渔船探索代码1--寻找最远的海岸线
    if (fishome <= 2){
        if (idleboat.size()!=0 && sailingboat.size() < 1){
            int Max = 0;
            int dx, dy;
            int x = idleboat[idleboat.size()-1].BlockDR;
            int y = idleboat[idleboat.size()-1].BlockUR;
            for (int i = 0; i < 128 ; i++){
                for (int j = 0; j < 128; j++){
                    if (seamap[i][j] == -2 && mymap[i][j] == 1 && (*info.theMap)[i][j].type == MAPPATTERN_OCEAN){
                        int dd = mdistance(x, y, i, j);
                        if (dd > Max){
                            Max = dd;
                            dx = i;
                            dy = j;
                        }
                    }
                }
            }
            double xx = dx*35.7, yy = dy*35.7;
            if (idleboat[idleboat.size()-1].NowState == 0){
                ai.HumanMove(idleboat[idleboat.size()-1].SN, xx, yy);
                sailingboat.push_back(idleboat[idleboat.size()-1]);
                idleboat.pop_back();
            }
        }
    }
    //捕鱼代码
       if (idleboat.size()!=0 && fishingboat.size() < 6){
           int a, b, c, d;
           int dd = distance(idleboat[idleboat.size()-1].BlockDR, idleboat[idleboat.size()-1].BlockUR, a, b, 11, 2);
           ai.HumanAction(idleboat[idleboat.size()-1].SN, distance(a, b, c, d, 6, 1));
           fishingboat.push_back(idleboat[idleboat.size()-1]);
           idleboat.pop_back();
       }
}

void attack(){
    tagArmy* enemy_army = nullptr;
    for (tagArmy& army : info.enemy_armies) {
        enemy_army = &army;
        break;
    }// 如果有敌军战船，再找我方战船
    if (enemy_army != nullptr && info.enemy_armies.size()) {
        for (tagArmy& army : info.armies) {
            // 命令所有空闲的战船攻击敌军战船
            if (army.Sort == AT_SHIP && army.NowState != HUMAN_STATE_ATTACKING) {
                ai.HumanAction(army.SN, enemy_army->SN);
            }
        }
    }//扣血躲伤害
}


//战船探索代码
void sailing(){
    int x, y;
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_SHIP){
            attack();
            if (army.NowState == 0){
                x = army.BlockDR, y = army.BlockUR;
                int dd = mdistance(x, y, x_aim, y_aim);
                if (dd <= 1 && find_land == 0){
                    if (x_aim > center_x){
                        x_aim = safe(x_aim + 2);
                        y_aim = safe(128 - x_aim);
                    }else{
                        x_aim = safe(x_aim - 2);
                        y_aim = safe(128 - x_aim);
                    }
                }
                //判断依据：敌方大陆
                if (((*info.theMap)[safe(x+1)][y].type == MAPPATTERN_GRASS || (*info.theMap)[x][safe(y+1)].type == MAPPATTERN_GRASS || (*info.theMap)[safe(x-1)][y].type == MAPPATTERN_GRASS || (*info.theMap)[x][safe(y-1)].type == MAPPATTERN_GRASS)
                   && (mymap[safe(x+1)][y] == 0 || mymap[x][safe(y+1)] == 0 || mymap[safe(x-1)][y] == 0 || mymap[x][safe(y-1)] == 0)){
                    find_land = 1;
                    fband_x = x, fband_y = y;
                    ai.DebugText("已探索到新大陆！");
                }
                if (find_aim(x,y,x_aim,y_aim)){
                    double xx = x_aim* 35.7, yy = y_aim* 35.7;
                    ai.HumanMove(army.SN, xx, yy);
                }
            }

        }
    }
}


//战船巡逻代码
void around(){
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_SHIP){
            attack();
            if (army.NowState == 0){
                int xa = army.BlockDR + getRandomNumber()*2;
                int ya = army.BlockUR + getRandomNumber()*2;
                if ((*info.theMap)[safe(xa)][safe(ya)].type == MAPPATTERN_UNKNOWN){
                    if (find_aim(army.BlockDR, army.BlockUR, xa, ya)){
                        double xx = xa* 35.7, yy = ya* 35.7;
                        ai.HumanMove(army.SN, xx, yy);
                        break;
                    }
                }
            }
        }
    }
}
void p(int x, int y, double& xx, double& yy){
    if ((*info.theMap)[safe(x+1)][y].type == MAPPATTERN_GRASS){
        xx = x*BLOCKSIDELENGTH + 18 + 12, yy = BLOCKSIDELENGTH + 18;
    }else if ((*info.theMap)[x][safe(y+1)].type == MAPPATTERN_GRASS){
        xx = x*BLOCKSIDELENGTH + 18, yy = y*BLOCKSIDELENGTH + 18 + 12;
    }else if ((*info.theMap)[safe(x-1)][y].type == MAPPATTERN_GRASS){
        xx = x*BLOCKSIDELENGTH + 18 - 12, yy = y*BLOCKSIDELENGTH + 18;
    }else if ((*info.theMap)[x][safe(y-1)].type == MAPPATTERN_GRASS){
        xx = x*BLOCKSIDELENGTH + 18, yy = y*BLOCKSIDELENGTH + 18 - 12;
    }
}


//运输船到达目的地代码
void sailing_aim(int t){
    int x, y;
    double dxx, dyy;
    distance(fband_x, fband_y, x, y, -5, 3);
    double xx = (x+0.5)*BLOCKSIDELENGTH, yy = (y+0.5)*BLOCKSIDELENGTH;
//    p(x, y, xx, yy);
    for (tagFarmer& farmer : info.farmers){
        if (farmer.SN == t){
            dxx = farmer.DR, dyy = farmer.UR;
            break;
        }
    }
    if (sqrt((dxx - xx)*(dxx - xx) + (dyy - yy)*(dyy -yy)) < 38){
        return;
    }else{
        ai.HumanMove(t, xx, yy);
    }

}
//运输船回家
void sailing_home(int t){
    int x, y, dx, dy;
    for (tagFarmer& farmer : info.farmers){
        if (farmer.SN == t){
            x = farmer.BlockDR, y = farmer.BlockUR;
            break;
        }
    }
    distance(x, y, dx, dy, 11, 2);
    double xx, yy;
    p(dx, dy, xx, yy);
    ai.HumanMove(t, xx, yy);
}
//安排人民上船
void aboard(int t, int dd){
    if (dd == 1){
        for (tagArmy& army : info.armies){
            if (army.Sort == AT_SCOUT && army.NowState == 0 && check_land(army.BlockDR, army.BlockUR) == 1){
                ai.HumanAction(army.SN, t);
                break;
            }
        }
    }else{
        for (tagFarmer& farmer : info.farmers){
            if (farmer.FarmerSort == 0 && farmer.NowState == 0 && check_land(farmer.BlockDR, farmer.BlockUR) == 1){
                ai.HumanAction(farmer.SN, t);
                break;
            }
        }
    }

}

bool to_the_band(int t){
    int x, y;
    double xx, yy;
    for (tagFarmer& farmer : info.farmers){
        if (farmer.SN == t){
            distance(farmer.BlockDR, farmer.BlockUR, x, y, -2, 3);
            break;
        }
    }
    p(x, y, xx, yy);
    for (tagFarmer& farmer : info.farmers){
        if (farmer.SN == t && farmer.NowState == 0){
            if (sqrt((farmer.DR - xx)*(farmer.DR - xx) + (farmer.UR - yy)*(farmer.UR -yy)) < 39 && farmer.SN == t){
                return true;
            }else{
                ai.HumanMove(t, xx, yy);
                break;
            }
        }

    }
    return false;
}


void transport(int t, int dd){
    for (tagFarmer& farmer : info.farmers){
        if (farmer.SN == t && farmer.NowState == 0){
            if (dd == 1){
                sailing_aim(t);
            }else{
                sailing_home(t);
            }
        }
    }
}


void building_add(int x, int y, int s, int k){
    for (int i = x; i < x + k; i++){
        for (int j = y; j < y + k; j++){
            if (i == x && j == y){
                mmap[i][j] = s;
            }else{
                mmap[i][j] = -1;
            }
        }
    }
}

void to_build(int type, int wood, string s, int num_aim){
    int num = counting(1, type);
    int x, y;
    if (num < num_aim){
        if (find_block(center_x, center_y, x, y, 3) && info.Wood >= wood){
            if (idleFarmer.size()!=0){
                ai.HumanBuild(idleFarmer[idleFarmer.size()-1].SN, type, x, y);
                ai.DebugText(QString::fromStdString(s) + ":" + QString::number(x) + "," + QString::number(y));
                building_add(x, y, 10, 3);
                buildingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);
                idleFarmer.pop_back();
            }else if (cuttingFarmer.size()!=0){
                ai.HumanBuild(cuttingFarmer[cuttingFarmer.size()-1].SN, type, x, y);
                ai.DebugText(QString::fromStdString(s) + ":" + QString::number(x) + "," + QString::number(y));
                building_add(x, y, 10, 3);
                buildingFarmer.push_back(cuttingFarmer[cuttingFarmer.size()-1]);// 加入建造农民数组
                cuttingFarmer.pop_back();
            }//如果没有空闲农民。赶紧安排一个砍树的来建
        }
    }
}

void build_home(){
    //在人口数量满了，就开始建房子
    int x, y;
    mark();
    if (info.Wood >= BUILD_HOUSE_WOOD && home_num < home_aim){
        if (info.Wood >= BUILD_HOUSE_WOOD){
            if (idleFarmer.size()!=0){
                if (find_block(idleFarmer[idleFarmer.size()-1].BlockDR, idleFarmer[idleFarmer.size()-1].BlockUR, x, y, 2)){
                    ai.HumanBuild(idleFarmer[idleFarmer.size()-1].SN, BUILDING_HOME, x, y);
                    ai.DebugText("房子:" + QString::number(x) + "," + QString::number(y));
                    building_add(x, y, 10, 2);
                    buildingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);
                    idleFarmer.pop_back();
                }
            }else if (cuttingFarmer.size()!=0){
                if (find_block(cuttingFarmer[cuttingFarmer.size()-1].BlockDR, cuttingFarmer[cuttingFarmer.size()-1].BlockUR, x, y, 2)){
                    ai.HumanBuild(cuttingFarmer[cuttingFarmer.size()-1].SN, BUILDING_HOME, x, y);
                    ai.DebugText("房子:" + QString::number(x) + "," + QString::number(y));
                    building_add(x, y, 10, 2);
                    buildingFarmer.push_back(cuttingFarmer[cuttingFarmer.size()-1]);// 加入建造农民数组
                    cuttingFarmer.pop_back();
                }
            }//如果没有空闲农民。赶紧安排一个砍树的来建
        }
    }
}
//防止建造中断
void build_add(){
    for (tagBuilding& building : info.buildings){
        if (building_document[building.SN] == 1 && building.Type != BUILDING_FARM){
            if (idleFarmer.size()!=0){
                ai.HumanAction(idleFarmer[idleFarmer.size()-1].SN, building.SN);
                buildingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);
                idleFarmer.pop_back();
            }else if (cuttingFarmer.size()!=0){
                ai.HumanAction(cuttingFarmer[idleFarmer.size()-1].SN, building.SN);
                buildingFarmer.push_back(cuttingFarmer[cuttingFarmer.size()-1]);
                cuttingFarmer.pop_back();
            }
        }
    }
    for(tagBuilding& building : info.buildings){
        if (building.Percent == 0){
            building_document[building.SN] = 1;
        }else{
            building_document[building.SN] = 0;
        }
    }
}

void build(){
    int market_flag = 0;
    for (tagBuilding& building : info.buildings){
        if (building.Type == BUILDING_MARKET && building.Percent >= 100){
            market_flag = 1;
        }
    }// 检测市场是否完全建造成功

    //补建
      build_add();


    //大兴房子基建--根据人口控制
      if (home_num < 6 || market_flag == 1){
          build_home();
      }


    //谷仓--市场--农场
      to_build(BUILDING_GRANARY, BUILD_GRANARY_WOOD, "谷仓", 1);
      for (tagBuilding& building : info.buildings){
          if (building.Type == BUILDING_GRANARY){
              if (building.Percent >= 100){
                  to_build(BUILDING_MARKET, BUILD_MARKET_WOOD, "市场", 1);
              }
          }
      }


    //农田计划


      int granary_x, granary_y;
      for (tagBuilding& building : info.buildings){
          if (building.Type == BUILDING_GRANARY){
              granary_x = building.BlockDR;
              granary_y = building.BlockUR;
          }
      }
      if (market_flag == 1){
          int farm_x, farm_y;
          if (info.Meat <= 300 && info.Wood >= 666 && farm_num < 4){
              if (find_block(granary_x, granary_y, farm_x, farm_y, 3)){
                  if (idleFarmer.size()!=0){
                      ai.HumanBuild(idleFarmer[idleFarmer.size()-1].SN, BUILDING_FARM, farm_x, farm_y);
                      ai.DebugText("农田" + QString::number(farm_num + 1) + ":" + QString::number(farm_x) + "," + QString::number(farm_y));
                      buildingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);
                      idleFarmer.pop_back();
                  }else if (cuttingFarmer.size()!=0){
                      ai.HumanBuild(cuttingFarmer[idleFarmer.size()-1].SN, BUILDING_FARM, farm_x, farm_y);
                      ai.DebugText("农田" + QString::number(farm_num + 1) + ":" + QString::number(farm_x) + "," + QString::number(farm_y));
                      buildingFarmer.push_back(cuttingFarmer[cuttingFarmer.size()-1]);
                      cuttingFarmer.pop_back();
                  }
              }else if(find_block(center_x, center_y, farm_x, farm_y, 3)){
                  if (idleFarmer.size()!=0){
                      ai.HumanBuild(idleFarmer[idleFarmer.size()-1].SN, BUILDING_FARM, farm_x, farm_y);
                      ai.DebugText("农田" + QString::number(farm_num + 1) + ":" + QString::number(farm_x) + "," + QString::number(farm_y));
                      buildingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);
                      idleFarmer.pop_back();
                  }else if (cuttingFarmer.size()!=0){
                      ai.HumanBuild(cuttingFarmer[idleFarmer.size()-1].SN, BUILDING_FARM, farm_x, farm_y);
                      ai.DebugText("农田" + QString::number(farm_num + 1) + ":" + QString::number(farm_x) + "," + QString::number(farm_y));
                      buildingFarmer.push_back(cuttingFarmer[cuttingFarmer.size()-1]);
                      cuttingFarmer.pop_back();
                  }
              }

          }
      }

      //兵营--靶场/马厩
      if (stage == 3 || (info.Wood >= 360 && market_flag)){
          to_build(BUILDING_ARMYCAMP, BUILD_ARMYCAMP_WOOD, "兵营", 1);
          for (tagBuilding& building : info.buildings){
              if (building.Type == BUILDING_ARMYCAMP){
                  if (building.Percent >= 100){
                       to_build(BUILDING_STABLE, BUILD_STABLE_WOOD, "马厩", 1);//只要马厩，建在船坞附近
                       to_build(BUILDING_RANGE, BUILD_RANGE_WOOD, "靶场", 1);
                  }
              }
          }
      }

}

//升级科技
void advance(){
    for (tagBuilding& building : info.buildings){
        if (building.Type == BUILDING_MARKET){
            if (stage >= 2 && info.Wood >= BUILDING_MARKET_WOOD_UPGRADE_WOOD && info.Meat >= BUILDING_MARKET_WOOD_UPGRADE_FOOD
               && building.Percent >= 100 && building.Project == 0){
                ai.BuildingAction(building.SN, BUILDING_MARKET_WOOD_UPGRADE);
                advance_wood = 1;
                break;
            }
            if ((stage >= 4 || info.Wood >= 100)&& info.Wood >= BUILDING_MARKET_GOLD_UPGRADE_WOOD && info.Meat >= BUILDING_MARKET_GOLD_UPGRADE_FOOD
               && building.Percent >= 100 && building.Project == 0){
                ai.BuildingAction(building.SN, BUILDING_MARKET_GOLD_UPGRADE);
                break;
            }
        }
    }
    for (tagBuilding& building : info.buildings){
        if (building.Type == BUILDING_STOCK){
            if ((stage >= 3 || info.Meat >= 500)&& info.Meat >= BUILDING_STOCK_UPGRADE_DEFENSE_INFANTRY_FOOD && building.Percent >= 100 && building.Project == 0){
                ai.BuildingAction(building.SN, BUILDING_STOCK_UPGRADE_DEFENSE_INFANTRY);
                break;
            }
            if ((stage >= 3 || info.Meat >= 500) && info.Meat >= BUILDING_STOCK_UPGRADE_USETOOL_FOOD && building.Percent >= 100 && building.Project == 0){
                ai.BuildingAction(building.SN, BUILDING_STOCK_UPGRADE_USETOOL);
                break;
            }
            if ((stage >= 3 || info.Meat >= 500) && info.Meat >= BUILDING_STOCK_UPGRADE_DEFENSE_ARCHER && building.Percent >= 100 && building.Project == 0){
                ai.BuildingAction(building.SN, BUILDING_STOCK_UPGRADE_DEFENSE_ARCHER);
                break;
            }
        }
    }
}

void army(){

    int horse_army = 0;
    int archer_army = 0;
    if (land_army == 0){
        for (tagArmy& myarmy : info.armies){
            if (myarmy.Sort == AT_SCOUT){
                horse_army++;
            }
        }
        if (horse_army < 3){
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_STABLE){
                    ai.BuildingAction(building.SN, BUILDING_STABLE_CREATE_SCOUT);
                    break;
                }
            }
        }
    }
    if (land_army == 1){
        for (tagArmy& myarmy : info.armies){
            if (myarmy.Sort == AT_SCOUT){
                horse_army++;
            }
            if (myarmy.Sort == AT_BOWMAN){
                archer_army++;
            }
        }
        if (horse_army < 4){
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_STABLE){
                    ai.BuildingAction(building.SN, BUILDING_STABLE_CREATE_SCOUT);
                    break;
                }
            }
        }
        if (archer_army < 4){
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_RANGE){
                    ai.BuildingAction(building.SN, BUILDING_RANGE_CREATE_BOWMAN);
                    break;
                }
            }
        }
    }

}

void d_build(){
    build_add();
    int x,y;
    if (find_gold == 1){
        if (stock_num < 6){
            int stock_x, stock_y;
            if (find_block(gold_x, gold_y, stock_x, stock_y, 3)){
                for (tagFarmer& landpeople : landFarmer){
                    if (landpeople.NowState == 0){
                        ai.HumanBuild(landpeople.SN, BUILDING_STOCK, stock_x, stock_y);
                        break;
                    }
                }
            }
        }
    }
}

bool gold_aim(int& x, int& y, int x_aim, int y_aim) {
    //动态调整步长（近距离走1格，远距离走2格）
    int dd = mdistance(x, y, x_aim, y_aim);
    int step = (dd <= 3) ? 1 : 2;

    int dx = 0, dy = 0;
    if (x < x_aim) dx = step;
    else if (x > x_aim) dx = -step;
    if (y < y_aim) dy = step;
    else if (y > y_aim) dy = -step;

    //优先沿直线移动（优先级：x方向→y方向→斜向）
    if (dx != 0 && (*info.theMap)[safe(x + dx)][y].type == MAPPATTERN_GRASS) {
        x += dx;
        return true;
    }
    if (dy != 0 && (*info.theMap)[x][safe(y + dy)].type == MAPPATTERN_GRASS) {
        y += dy;
        return true;
    }
    if (dx != 0 && dy != 0) {
        if ((*info.theMap)[safe(x + dx)][safe(y + dy)].type == MAPPATTERN_GRASS) {
            x += dx;
            y += dy;
            return true;
        }
        if ((*info.theMap)[safe(x + dx)][safe(y - dy)].type == MAPPATTERN_GRASS) {
            x += dx;
            y -= dy;
            return true;
        }
        if ((*info.theMap)[safe(x - dx)][safe(y + dy)].type == MAPPATTERN_GRASS) {
            x -= dx;
            y += dy;
            return true;
        }
    }
    return false;
}

//聚集战船
static int www = 0;
void concre(){
    p(fband_x, fband_y, ab_x, ab_y);
    if (www == 0){
        for (tagArmy& army : info.armies){
            if (army.Sort == AT_SHIP){
                ai.HumanMove(army.SN, ab_x, ab_y);
            }
        }
        www = 1;
    }
}

void attack2(){
    tagArmy* enemy_army = nullptr;
    for (tagArmy& army : info.enemy_armies) {
        enemy_army = &army;
        break;
    }// 如果有敌军战船，再找我方战船
    if (enemy_army != nullptr && info.enemy_armies.size()) {
        for (tagArmy& army : info.armies) {
            if (army.Sort != AT_SHIP && army.NowState != HUMAN_STATE_ATTACKING) {
                ai.HumanAction(army.SN, enemy_army->SN);
            }
        }
    }//抓人
    tagBuilding* enemy_building = nullptr;
    for (tagBuilding& ebuilding : info.enemy_buildings) {
        enemy_building = &ebuilding;
        break;
    }
    if (enemy_building != nullptr && info.enemy_buildings.size()) {
        for (tagArmy& army : info.armies) {
            if (army.Sort != AT_SHIP && army.NowState != HUMAN_STATE_ATTACKING) {
                ai.HumanAction(army.SN, enemy_building->SN);
            }
        }
    }//打建筑
};

//战船骗兵
void fake_fight(){
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_SCOUT && army.Blood < 80){
                ai.HumanMove(army.SN, ab_x, ab_y);
                break;
        }
    }
}
//骑兵探索代码
void exploring(){
    int x, y;
    for (tagArmy& army : info.armies){
        if (army.Sort == AT_SCOUT){
            attack2();
            if (army.NowState == 0){
                x = army.BlockDR, y = army.BlockUR;
                int dd = mdistance(x, y, x_aim2, y_aim2);
                if (dd <= 1 && find_gold == 0){
                    if (x_aim2 > 64){
                        x_aim2 = 127;
                    }else{
                        x_aim2 = 0;
                    }
                    if (y_aim2 > 64){
                        y_aim2 = 127;
                    }else{
                        y_aim2 = 0;
                    }
                }
                //判断依据：找到对面的箭塔
                for (tagBuilding& ebuilding : info.enemy_buildings){
                    if (ebuilding.Type == BUILDING_ARROWTOWER){
                        find_gold = 1;
                        ai.DebugText("发现金矿");
                        gold_x = ebuilding.BlockDR, gold_y = ebuilding.BlockUR;
                        break;
                    }
                }
//                if (gold_aim(x,y,x_aim2,y_aim2)){
//                    double xx = x_aim2* 35.7, yy = y_aim2* 35.7;
//                    ai.HumanMove(army.SN, xx, yy);
//                    ai.DebugText("探索移动到：" + QString::number(xx) + " " + QString::number(yy));
//                }
                int xa = army.BlockDR + getRandomNumber()*2;
                int ya = army.BlockUR + getRandomNumber()*2;
                if ((*info.theMap)[safe(xa)][safe(ya)].type == MAPPATTERN_UNKNOWN){
                    if (gold_aim(army.BlockDR, army.BlockUR, xa, ya)){
                        double xx = xa* 35.7, yy = ya* 35.7;
                        ai.HumanMove(army.SN, xx, yy);
                        break;
                    }
                }

            }
        }
    }
}

int is_explore = 0;
void to_explore(){
    if (info.enemy_armies.size()){
        is_explore = 0;
    }else{
        is_explore = 1;
    }
    if (is_explore == 0){
        fake_fight();
    }else{
        exploring();
    }
}



void c(int& x, int& y){
    if (abs(center_x-64) > abs(center_y-64)){
        if (center_x - 64 > 0){
            x = 0;
            y = safe(64 - 64*(center_y-64)/(center_x-64));
        }else{
            x = 127;
            y = safe(64 + 63*(center_y-64)/(center_x-64));
        }
    }else{
        if (center_x - 64 > 0){
            x = safe(64 - 64*(center_x-64)/(center_y-64));
            y = 0;
        }else{
            x = safe(64 + 63*(center_x-64)/(center_y-64));
            y = 127;
        }
    }
}



//战船的生产和销毁
void fight_boat(){
    int a, b;
    int t = distance(64, 64, a, b, 11, 2);
    int dx, dy;
    if (fightingboat.size() >= fight_aim){
        fight_flag = 1;
    }
    if (advance_wood == 1 && fight_flag == 0){
        for (tagBuilding& building : info.buildings){
            if (building.SN == t){
                dx = building.BlockDR, dy = building.BlockUR;
            }
            if (building.Type == BUILDING_DOCK && building.Percent == 100 && building.Project == 0 && fightingboat.size() < fight_aim && building.SN == t
               && info.Wood >= BUILDING_DOCK_CREATE_SHIP_WOOD && info.farmers.size() + info.armies.size() < info.Human_MaxNum ){ 
                ai.BuildingAction(building.SN, BUILDING_DOCK_CREATE_SHIP);
                break;
            }
        }
        for (tagBuilding& building : info.buildings){
            if (building.Type == BUILDING_DOCK && mdistance(building.BlockDR, building.BlockUR, dx, dy) <= 6){
                if (building.Percent == 100 && building.Project == 0 && fightingboat.size() < fight_aim
                   && info.Wood >= BUILDING_DOCK_CREATE_SHIP_WOOD && info.farmers.size() + info.armies.size() < info.Human_MaxNum){
                    ai.BuildingAction(building.SN, BUILDING_DOCK_CREATE_SHIP);
                    break;
                }
            }
        }
    }
//    //战船销毁
//    if (fight_flag == 1 && find_land == 1){
//        if (fightingboat.size() > 10){
//            ai.HumanAction(fightingboat[fightingboat.size()-1].SN, fightingboat[fightingboat.size()-1].SN);
//        }
//    }


}


bool check_gold(int x, int y){
    for (int i = x - 1; i <= x + 1; i++){
        for (int j = y - 1; j <= y + 1; j++){
            if (mmap[safe(i)][safe(j)] != 8){
                return true;
            }
        }
    }
    return false;
}

 //金矿的寻找
void gold(){
    int x, y;
    for (tagResource& resource : info.resources){
        if (resource.Type == RESOURCE_GOLD){
            if (check_gold(resource.BlockDR, resource.BlockUR)){
                for (tagFarmer& goldf : landFarmer){
                    if (goldf.NowState == 0){
                        ai.HumanAction(goldf.SN, resource.SN);
                    }
                }
            }
        }
    }
}


void UsrAI::processData()
{
    info = getInfo();
    for (tagBuilding& building : info.buildings) {
        if (building.Type == BUILDING_CENTER) {
            center_x = building.BlockDR;
            center_y = building.BlockUR;
            //cout << "Center position:" << center_x << " " << center_y << endl;
        }
    }

    management();
    mark();
    assign();
    seaBank();
    walk();
    if (info.civilizationStage == CIVILIZATION_STONEAGE){
        stage = 1;
    }else if (find_gold == 0 && find_land == 1){
        stage = 3;
    }else if (find_gold == 1){
        stage = 4;
    }else if (info.civilizationStage == CIVILIZATION_TOOLAGE){
        stage = 2;
    }
    if (stage == 1){ // 阶段一: 建四个房子，两个船坞，升级时代
    //初始化我方大陆
        x_aim = 127 - center_x;
        y_aim = 127 - center_y;
        c(x_aim2,y_aim2);
        myland();
        build_add();
    //初始化市镇中心坐标

    //开局建两个房屋，然后再进阶为四个
        if (home_num < home_aim){
//            for (int i = 0; i < 2; i++){
//                if (find_block(idleFarmer[idleFarmer.size()-1].BlockDR, idleFarmer[idleFarmer.size()-1].BlockUR, home_x, home_y, 2)){
//                    HumanBuild(idleFarmer[idleFarmer.size()-1].SN, BUILDING_HOME, home_x, home_y);
//                    buildingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);// 加入建造农民数组
//                    idleFarmer.pop_back();
//                    //cout << "Home position: " << home_x+i*2 << "," << home_y << endl;
//                }
//            }//这是房子建在人脚下的策略，暂时不用
            if (find_home(center_x+1,center_y+1,home_x,home_y) && info.Wood >= BUILD_HOUSE_WOOD*2){
                for (int i = 0; i < 2; i++){
                    if (idleFarmer.size()!=0){
                        HumanBuild(idleFarmer[idleFarmer.size()-1].SN, BUILDING_HOME, home_x, home_y+i*2);
                        buildingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);// 加入建造农民数组
                        idleFarmer.pop_back();
                        DebugText("Home position:" + QString::number(home_x) + "," + QString::number(home_y+i*2));
                    }else if (cuttingFarmer.size()!=0){
                        HumanBuild(cuttingFarmer[cuttingFarmer.size()-1].SN, BUILDING_HOME, home_x, home_y+i*2);
                        buildingFarmer.push_back(cuttingFarmer[cuttingFarmer.size()-1]);// 加入建造农民数组
                        cuttingFarmer.pop_back();
                        DebugText("Home position:" + QString::number(home_x) + "," + QString::number(home_y+i*2));
                    }//如果没有空闲农民。赶紧安排一个砍树的来建
                }
            }
        }

    //石器时代人口分布：6艘船、14个人
        for (tagBuilding& building : info.buildings){
            if (building.Type == BUILDING_DOCK && building.Percent == 100 && building.Project == 0
               && info.Wood >= BUILDING_DOCK_CREATE_SAILING_WOOD && boat_num < boat_aim){
                BuildingAction(building.SN, BUILDING_DOCK_CREATE_SAILING);
                boat_num++;
                break;
            }
        }
        for (tagBuilding& building : info.buildings) {
            if (building.Type == BUILDING_CENTER && building.Project == 0 && info.Meat >= BUILDING_CENTER_CREATEFARMER_FOOD &&
               info.farmers.size() < info.Human_MaxNum && farmer_num < farmer_aim) {
                BuildingAction(building.SN, BUILDING_CENTER_CREATEFARMER);
                break;
            }
        }//按帧执行操作，每帧只执行一次就行

    //船坞计划一期--建在离市镇中心最近的
        int fishome_x, fishome_y;
        if (home_num >= 2){
            if (dock_num < 1 && info.Wood >= BUILD_DOCK_WOOD){
                distance(center_x, center_y, fishome_x, fishome_y, 6, 1);//先找离市镇中心最近的渔场，然后在离渔场最近的地方建船坞
                if (find_shore_block(fishome_x, fishome_y, dock_x, dock_y)){
                    if (idleFarmer.size()!=0){
                        HumanBuild(idleFarmer[idleFarmer.size()-1].SN, BUILDING_DOCK, dock_x, dock_y);
                        DebugText("船坞一期：" + QString::number(dock_x) + "," + QString::number(dock_y));
                        buildingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);
                        idleFarmer.pop_back();
                    }else if (cuttingFarmer.size()!=0){
                        HumanBuild(cuttingFarmer[cuttingFarmer.size()-1].SN, BUILDING_DOCK, dock_x, dock_y);
                        DebugText("船坞一期：" + QString::number(dock_x) + "," + QString::number(dock_y));
                        buildingFarmer.push_back(cuttingFarmer[cuttingFarmer.size()-1]);// 加入建造农民数组
                        cuttingFarmer.pop_back();
                    }//如果没有空闲农民。赶紧安排一个砍树的来建

                }
            }
        }

    //船坞计划二期--寻找新的船坞点
        if (boat_num == 4){
            if (dock_num < 2 && info.Wood >= BUILD_DOCK_WOOD){
                for (tagBuilding& building : info.buildings){
                    if (building.Type == BUILDING_DOCK){
                        dock_x = building.BlockDR;
                        dock_y = building.BlockUR;
                    }
                }
                farther(dock_x, dock_y, fishome_x, fishome_y, 6);//先找离船坞最远的渔场，然后在离渔场最近的地方建船坞
                if (find_shore_block(fishome_x, fishome_y, dock_x, dock_y)){
                    if (idleFarmer.size()!=0){
                        HumanBuild(idleFarmer[idleFarmer.size()-1].SN, BUILDING_DOCK, dock_x, dock_y);
                        DebugText("船坞二期：" + QString::number(dock_x) + "," + QString::number(dock_y));
                        buildingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);
                        idleFarmer.pop_back();
                    }else if (cuttingFarmer.size()!=0){
                        HumanBuild(cuttingFarmer[cuttingFarmer.size()-1].SN, BUILDING_DOCK, dock_x, dock_y);
                        DebugText("船坞二期：" + QString::number(dock_x) + "," + QString::number(dock_y));
                        buildingFarmer.push_back(cuttingFarmer[cuttingFarmer.size()-1]);// 加入建造农民数组
                        cuttingFarmer.pop_back();
                    }
                }
            }
        }

     //捕鱼代码
        fish();

    //房屋一建好，就开始砍树
        if (home_num >= 2 || dock_num >= 1){
            cut();
        }

    //在捕猎的时候，离羚羊最近的地方建造仓库
        if (home_num >= 3){
            stock_num = counting(1, BUILDING_STOCK);
            // 检查是否已经建造了仓库
            int stock_x = 0, stock_y = 0;
            if (stock_num < 2){
                for (tagResource& resource : info.resources) {
                    // RESOURCE_TYPE可以改为RESOURCE_STONE、RESOURCE_GAZELLE、RESOURCE_GOLD等
                    if (resource.Type == RESOURCE_GAZELLE) {
                        begin_x[1] = resource.BlockDR;
                        begin_y[1] = resource.BlockUR;
                        break;
                    }
                }
                if (stock_num < 2 && find_block(begin_x[1], begin_y[1], stock_x, stock_y,3)) {
                    // 这里未判断该地区是否有其他对象占用，若占用则建造失败，下一帧从失败处开始搜索
                    if(info.Wood >= BUILD_STOCK_WOOD && idleFarmer.size()!=0){
                        HumanBuild(idleFarmer[idleFarmer.size()-1].SN, BUILDING_STOCK, stock_x, stock_y);
                        DebugText("仓库：" + QString::number(stock_x) + "," + QString::number(stock_y));
                        buildingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);
                        idleFarmer.pop_back();
                    }else if(info.Wood >= BUILD_STOCK_WOOD && cuttingFarmer.size()!=0){
                        HumanBuild(cuttingFarmer[cuttingFarmer.size()-1].SN, BUILDING_STOCK, stock_x, stock_y);
                        DebugText("仓库：" + QString::number(stock_x) + "," + QString::number(stock_y));
                        buildingFarmer.push_back(cuttingFarmer[cuttingFarmer.size()-1]);
                        cuttingFarmer.pop_back();
                    }
                }
                begin_x[1] = stock_x;
                begin_y[1] = stock_y;
                //仓库已建好
            }
        }

    //捕猎模块，如果没有羊了就不捕猎了
        int hunt_flag = 0;
        for (tagResource& resource : info.resources){
            if (resource.Type == RESOURCE_GAZELLE){
                hunt_flag = 1;
                break;
            }
        }
        if(hunt_flag == 1){
            hunt();
        }

    //500食物，升级工业时代
        info = getInfo();
        for (tagBuilding& building : info.buildings){
            if (building.Type == BUILDING_CENTER && building.Project == 0 && info.civilizationStage == CIVILIZATION_STONEAGE && info.Meat >= 500){
                BuildingAction(building.SN, BUILDING_CENTER_UPGRADE);
                DebugText("Era upgrade!");
            }
        }
    }

    if (stage == 2){ // 工具时代打法
      //人口升级
        info = getInfo();
        for (tagBuilding& building : info.buildings) {
            if (building.Type == BUILDING_CENTER && building.Project == 0 && info.Meat >= BUILDING_CENTER_CREATEFARMER_FOOD &&
               info.farmers.size() + info.armies.size() < info.Human_MaxNum && farmer_num < farmer_aim) {
                BuildingAction(building.SN, BUILDING_CENTER_CREATEFARMER);
                break;
            }
        }//按帧执行操作，每帧只执行一次就行

      //建造模块
        info = getInfo();
        build();

      //升级模块
        info = getInfo();
        advance();

      //采石模块
        stone();

      //砍树模块
        cut();

      //捕鱼模块
        fish();

      //捕猎模块，如果没有羊了就不捕猎了
        int hunt_flag = 0;
        for (tagResource& resource : info.resources){
            if (resource.Type == RESOURCE_GAZELLE){
                hunt_flag = 1;
                break;
            }
        }
        if (hunt_flag == 1){
            hunt();
        }
      //海军备战
        int a, b;
        int t = distance(64, 64, a, b, 11, 2);
        info = getInfo();
        //建造两个船坞来建船
        if (dock_num < 3 && info.Wood >= BUILD_DOCK_WOOD){
            if (find_shore_block(a, b, dock_x, dock_y)){
                if (idleFarmer.size()!=0){
                    HumanBuild(idleFarmer[idleFarmer.size()-1].SN, BUILDING_DOCK, dock_x, dock_y);
                    DebugText("船坞三期：" + QString::number(dock_x) + "," + QString::number(dock_y));
                    buildingFarmer.push_back(idleFarmer[idleFarmer.size()-1]);
                    idleFarmer.pop_back();
                }else if (cuttingFarmer.size()!=0){
                    HumanBuild(cuttingFarmer[cuttingFarmer.size()-1].SN, BUILDING_DOCK, dock_x, dock_y);
                    DebugText("船坞三期：" + QString::number(dock_x) + "," + QString::number(dock_y));
                    buildingFarmer.push_back(cuttingFarmer[cuttingFarmer.size()-1]);// 加入建造农民数组
                    cuttingFarmer.pop_back();
                }//如果没有空闲农民。赶紧安排一个砍树的来建

            }
        }

        fight_boat();



      //战船探索
        if (find_land == 0){
            if (fight_num == 12){
                fight_flag = 1;
            }
        }
        if (find_land == 0 && fight_flag == 1){
            sailing();
        }
        if (find_land == 1){
            around();
        }

    }

    if (stage == 3){ // 探索成功，备战军队
        info = getInfo();
        for (tagBuilding& building : info.buildings) {
            if (building.Type == BUILDING_CENTER && building.Project == 0 && info.Meat >= BUILDING_CENTER_CREATEFARMER_FOOD &&
               info.farmers.size() + info.armies.size() < info.Human_MaxNum && farmer_num < farmer_aim) {
                BuildingAction(building.SN, BUILDING_CENTER_CREATEFARMER);
                break;
            }
        }//按帧执行操作，每帧只执行一次就行

        //战船巡逻
           around();

        //建造模块
          info = getInfo();
          build();

        //升级模块
          info = getInfo();
          advance();

        //采石模块
          stone();

        //砍树模块
          cut();

        //捕鱼模块--忘记了
          fish();

        //战船的生产和销毁
          fight_boat();

        //运输船
          info = getInfo();
          int a, b, dx, dy;
          int t = distance(64, 64, a, b, 11, 2);
          transport_num = 0;
          for (tagFarmer& farmer : info.farmers){
              if (farmer.FarmerSort == 1){
                  transport_num++;
              }
          }
          for (tagBuilding& building : info.buildings){
              if (building.SN == t){
                  dx = building.BlockDR, dy = building.BlockUR;
              }
              if (building.Type == BUILDING_DOCK && building.Percent == 100 && building.Project == 0 && transport_num < transport_aim && building.SN == t
                 && info.Wood >= BUILDING_DOCK_CREATE_WOOD_BOAT_WOOD && info.farmers.size() + info.armies.size() < info.Human_MaxNum ){
                  BuildingAction(building.SN, BUILDING_DOCK_CREATE_WOOD_BOAT);
                  transport_num++;
                  break;
              }
          }
          //第一批带一船骑兵好吧
            army();
          if (land_army == 0){
              //运输到对岸
                for (tagFarmer& farmer : info.farmers){
                    if (farmer.FarmerSort == 1){
                        if (farmer.Resource < 4){
                            if (farmer.Resource == 3){
                                aboard(farmer.SN, 0);
                                break;
                            }
                            if (check_land(farmer.BlockDR, farmer.BlockUR) == 1 && to_the_band(farmer.SN)){
                                aboard(farmer.SN, 1);
                                break;
                            }
                        }else if (farmer.Resource == 4 && farmer.NowState == HUMAN_STATE_IDLE){
                            transport(farmer.SN, 1);
                            break;
                        }
                    }
                }
              //回家
                for (tagFarmer& farmer : info.farmers){
                    if (farmer.FarmerSort == 1 && farmer.Resource == 0 && farmer.NowState == HUMAN_STATE_IDLE){
                        if (check_land(farmer.BlockDR, farmer.BlockUR) == 0){
                            transport(farmer.SN, 0);
                            break;
                        }
                    }
                }
          }
          if (land_army == 1 && is_explore == 1){
              //运输到对岸
                for (tagFarmer& farmer : info.farmers){
                    if (farmer.FarmerSort == 1){
                        if (farmer.Resource < 5){
                            if (check_land(farmer.BlockDR, farmer.BlockUR) == 1 && to_the_band(farmer.SN)){
                                aboard(farmer.SN, 1);
                                aboard(farmer.SN, 0);
                                break;
                            }
                        }else if (farmer.Resource == 5 && farmer.NowState == HUMAN_STATE_IDLE){
                            transport(farmer.SN, 1);
                            break;
                        }
                    }
                }
              //回家
                for (tagFarmer& farmer : info.farmers){
                    if (farmer.FarmerSort == 1 && farmer.Resource == 0 && farmer.NowState == HUMAN_STATE_IDLE){
                        if (check_land(farmer.BlockDR, farmer.BlockUR) == 0){
                            transport(farmer.SN, 0);
                            break;
                        }
                    }
                }
          }

          for (tagArmy& army : info.armies){
              if (army.Sort == AT_SCOUT && check_land(army.BlockDR, army.BlockUR) == 0){
                  land_army = 1;
//                  to_explore();
              }
          }
          if (land_army == 1){
              concre();
          }



    }

    if (stage == 4){ // 在地方大陆建造军队，寻找金矿
        attack2();
//        //砍树
//        cut();
//        advance();
//        //战船销毁

//        if (land_army == 1 && is_explore == 1){
//            //运输到对岸
//              for (tagFarmer& farmer : info.farmers){
//                  if (farmer.FarmerSort == 1){
//                      if (farmer.Resource < 5){
//                          if (check_land(farmer.BlockDR, farmer.BlockUR) == 1 && to_the_band(farmer.SN)){
//                              aboard(farmer.SN, 1);
//                              aboard(farmer.SN, 0);
//                              break;
//                          }
//                      }else if (farmer.Resource == 5 && farmer.NowState == HUMAN_STATE_IDLE){
//                          transport(farmer.SN, 1);
//                          break;
//                      }
//                  }
//              }
//            //回家
//              for (tagFarmer& farmer : info.farmers){
//                  if (farmer.FarmerSort == 1 && farmer.Resource == 0 && farmer.NowState == HUMAN_STATE_IDLE){
//                      if (check_land(farmer.BlockDR, farmer.BlockUR) == 0){
//                          transport(farmer.SN, 0);
//                          break;
//                      }
//                  }
//              }
//        }
//        for (tagArmy& army : info.armies){
//            if (army.Sort == AT_SCOUT && check_land(army.BlockDR, army.BlockUR) == 0){
//                land_army = 1;
//                to_explore();
//            }
//        }
//        d_build();
    }
}

