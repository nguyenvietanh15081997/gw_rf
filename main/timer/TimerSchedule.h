#pragma once

#include <vector>
#include <mutex>
#include <functional>
#include "Rule.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

using namespace std;

typedef function<void()> TimerCallbackFunc;

class Timer
{
private:
	int index;
	int time;
	int repeat;

public:
	TimerCallbackFunc timerCallbackFunc;
	Rule *rule;
	Timer(int index, int time, TimerCallbackFunc timerCallbackFunc, int repeat = -1);
	Timer(int index, int time, Rule *rule);

	int GetIndex();
	int GetTime();
	int GetRepeat();
	bool IsAtTime(int time);
};

class TimerSchedule
{
private:
	int index;

public:
	mutex mtx;
	QueueHandle_t queue;

	TimerSchedule();
	~TimerSchedule();
	vector<Timer *> timerList;

	void init();
	int RegisterTimer(string timer, TimerCallbackFunc timerCallbackFunc, int repeat = -1);
	int RegisterTimer(int time, TimerCallbackFunc timerCallbackFunc, int repeat = -1);
	int RegisterTimer(string timer, Rule *rule);
	int RegisterTimer(int time, Rule *rule);
	int UnregisterTimer(int index);
};

extern TimerSchedule *timerSchedule;
