#pragma once

#include <vector>
#include <mutex>
#include <functional>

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
	Timer(int index, int time, TimerCallbackFunc timerCallbackFunc, int repeat = -1);

	int GetIndex();
	int GetTime();
	int GetRepeat();
	void run();
};

class TimerSchedule
{
private:
	int index;

public:
	mutex mtx;

	TimerSchedule();
	vector<Timer *> timerList;

	void init();
	int RegisterTimer(string timer, TimerCallbackFunc timerCallbackFunc, int repeat = -1);
	int RegisterTimer(int time, TimerCallbackFunc timerCallbackFunc, int repeat = -1);
	int UnregisterTimer(int index);
};

extern TimerSchedule *timerSchedule;
