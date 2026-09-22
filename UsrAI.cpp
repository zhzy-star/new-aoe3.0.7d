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
int center_x, center_y = 0;
enum stage{first,second,third};

std::vector<tagFarmer>idleFarmer;
std::vector<tagFarmer>collectFarmer;
std::vector<tagFarmer>huntFarmer;
std::vector<tagFarmer>cutFarmer;
std::vector<tagFarmer>stoneFarmer;
std::vector<tagFarmer>goldFarmer;
std::vector<tagFarmer>buildFarmer;

UsrAI ai;

// 功能函数
void mmap(){
    memset(my_map, 0, sizeof(my_map));
    for (tagBuilding& building : info.buildings){
        my_map[building.BlockDR][building.BlockUR] = 100;
        if (building.Type == BUILDING_CENTER){
            center_x = building.BlockDR;
            center_y = building.BlockUR;
        }
        int k;
        switch (building.Type) {
        case BUILDING_CENTER:
            k = 3;
            break;
        case BUILDING_HOME:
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
}

// 安全函数--用于不越界
int safe(int x) {
    if (x >= 100) return 99;
    if (x < 0)    return 0;
    return x;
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
        if (building.Type == type){
            count++;
        }
    }
    return count;
}
int find_object(int x, int y, int type, int flag){

    // flag 另有作用，暂时不设计
    int f = 0;
    double distance;
    int aim_SN;
    for (tagResource& resource : info.resources){
        if (resource.Type == type){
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

//农民分类
void farmer_classify(){
    std::unordered_map<int,int> hash;
    for (tagResource& resource : info.resources){
        hash[resource.SN] = resource.Type;
    }
    collectFarmer.clear();
    huntFarmer.clear();
    cutFarmer.clear();
    stoneFarmer.clear();
    goldFarmer.clear();
    for (tagFarmer& farmer : info.farmers){
        int t = hash.count(farmer.WorkObjectSN) ? hash[farmer.WorkObjectSN] : -1;
        if (t == RESOURCE_BUSH)    collectFarmer.push_back(farmer);
        if (t == RESOURCE_GAZELLE) huntFarmer.push_back(farmer);
        if (t == RESOURCE_TREE)    cutFarmer.push_back(farmer);
        if (t == RESOURCE_STONE) stoneFarmer.push_back(farmer);
        if (t == RESOURCE_GOLD) goldFarmer.push_back(farmer);
    }
}

// 农民动作函数
void collect_fruit(int num){
    int farmer_num = collectFarmer.size();
    if (farmer_num < num){
        for (idleFarmer& farmer : info.farmers){
            if (farmer.NowState == HUMAN_STATE_IDLE){
                ai.HumanAction(farmer.SN, find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_BUSH, 0));
                break;
            }
        }
    }
}
void hunt_gazelle(int num){
    if (num == 1){
        for (tagFarmer& farmer : info.farmers){
            ai.HumanMove();
        }
    }
    // 一个人看到羚羊先停下，两个人一起打，全部打死再采集
    // 然后派两个人个人造仓库，剩下的都采集
    int farmer_num = huntFarmer.size();
    if (farmer_num < num){
        for (tagFarmer& farmer : info.farmers){
            if (farmer.NowState == HUMAN_STATE_IDLE){
                ai.HumanAction(farmer.SN, find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_GAZELLE,0));
                break;
            } // 待优化：如何让人群先瞄准其中一个羚羊，打死了再看新的
        }
    }
}
void cut_tree(int num){
    int farmer_num = cutFarmer.size();
    if (farmer_num < num){
        for (tagFarmer& farmer : info.farmers){
            if (farmer.NowState == HUMAN_STATE_IDLE){
                ai.HumanAction(farmer.SN, find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_TREE,0));
                break;
            }
        }
    }
}
void dig_stone(int num){
    int farmer_num = stoneFarmer.size();
    if (farmer_num < num){
        for (tagFarmer& farmer : info.farmers){
            if (farmer.NowState == HUMAN_STATE_IDLE){
                ai.HumanAction(farmer.SN, find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_STONE,0));
                break;
            }
        }
    }
}
void dig_gold(int num){
    int farmer_num = goldFarmer.size();
    if (farmer_num < num){
        for (tagFarmer& farmer : info.farmers){
            if (farmer.NowState == HUMAN_STATE_IDLE){
                ai.HumanAction(farmer.SN, find_object(farmer.BlockDR, farmer.BlockUR, RESOURCE_STONE,0));
                break;
            }
        }
    }
}
void build(int type, int aim_x, int aim_y, int k, int num){
    int building_num = count_building(type);
    if (building_num >= num){
        return;
    }
    int x=0, y=0;
    for (tagFarmer& farmer : info.farmers){
        if (farmer.NowState == HUMAN_STATE_IDLE){
            if (find_land(aim_x, aim_y, x, y, k)){
                ai.HumanBuild(farmer.SN, type, x, y);
                break;
            }
        }
    }
}
void farm(){}
void explore(){}

// 防御函数
void defend(){}
void dodge(){}
void technology_advance(){}

// 阶段管理函数
void manage(){
    if (stage == first){
        // 开局4个浆果，3个砍树，1个修房子
        // 先修两个房子，房子修好之后6个浆果
        // 剩下的人打猎
        int k = min(int(info.Human_Num) - 4, 6);
        collect_fruit(k);
        cut_tree(3);
        build(BUILDING_HOME, center_x, center_y, 2, 4);
        if (info.Human_MaxNum > int(info.Human_Num) && info.Meat >= BUILDING_CENTER_CREATEFARMER_FOOD){
            for (tagBuilding& building : info.buildings){
                if (building.Type == BUILDING_CENTER && building.ProjectPercent <= 0){
                    ai.BuildingAction(building.SN, BUILDING_CENTER_CREATEFARMER);
                }
            }
        }
        if (int(info.Human_Num) > 10){
            hunt_gazelle(info.Human_Num - 9);
        }
        explore();
    }
}


void UsrAI::processData()
{
    //DebugText(QString::number(center_x) + "," + QString::number(center_y));
    info = getInfo();
    mmap();
}
