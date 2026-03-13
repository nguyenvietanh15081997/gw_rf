#pragma once

#include <string>
#include <vector>
#include <mutex>
#include "json.h"
#include "Object.h"
#include "Device.h"
#include "Group.h"
using namespace std;

class Room : public Group
{
private:
	string dataConfig;
	mutex mtxGroup;
	mutex mtxRule;

public:
	vector<Group *> groupList;
	vector<Rule *> ruleList;

	Room(string id, uint16_t addr, string name);
	~Room();

	int GetPositionGroup(Group *group);
	int GetPositionRule(Rule *rule);
	
	int AddDevice(Device *device, bool sendBle, bool addDb);
	int DelDevice(Device *device, bool sendBle, bool delDb);
	int AddGroup(Group *group, bool isAddGateway, bool isAddDatabase);
	int DelGroup(Group *group, bool delDb);
	int AddRule(Rule *rule, bool isAddGateway, bool isAddDatabase);
	int DelRule(Rule *rule, bool delDb);

	string GetDataConfig();
	void SetDataConfig(string dataConfig);
};
