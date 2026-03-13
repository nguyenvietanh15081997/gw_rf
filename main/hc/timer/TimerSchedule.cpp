#include "TimerSchedule.h"
#include <unistd.h>
#include "Util.h"
#include "Log.h"
#include "ErrorCode.h"
#include <thread>

TimerSchedule *timerSchedule = NULL;

Timer::Timer(int index, int time, TimerCallbackFunc timerCallbackFunc, int repeat)
{
	this->index = index;
	this->time = time;
	this->repeat = repeat;
	this->timerCallbackFunc = timerCallbackFunc;
}

int Timer::GetIndex()
{
	return index;
}

int Timer::GetTime()
{
	return time;
}

int Timer::GetRepeat()
{
	return repeat;
}

static void TimerDoThread(void *data)
{
	LOGI("TimerDoThread Start");
	Timer *timer = (Timer *)data;
	try
	{
		timer->timerCallbackFunc();
	}
	catch (...)
	{
		LOGE("Timer run error");
	}
}

void Timer::run()
{
	LOGD("run");
	thread timerDoThread(TimerDoThread, this);
	timerDoThread.detach();
}

TimerSchedule::TimerSchedule()
{
	index = 0;
}

static void TimerThread(void *data)
{
	LOGI("Start Timer Thread");
	TimerSchedule *timerSchedule = (TimerSchedule *)data;
	int currentTimer, oldTimer = 0;
	int currentWeekDay;
	while (1)
	{
		if (!Util::HaveRTC())
		{
			LOGW("Cannot get RTC");
			sleep(60);
		}
		else
		{
			currentTimer = Util::GetCurrentTimer();
			currentWeekDay = Util::GetCurrentWeekDay();
			if (currentTimer != oldTimer)
			{
				timerSchedule->mtx.lock();
				for (auto &timer : timerSchedule->timerList)
				{
					if (oldTimer < timer->GetTime() && timer->GetTime() <= currentTimer)
					{
						if (((timer->GetRepeat() == 0)) | (timer->GetRepeat() == -1) | (Util::CheckDayInWeek(currentWeekDay, timer->GetRepeat())))
							timer->run();
					}
				}
				timerSchedule->mtx.unlock();
				oldTimer = currentTimer;
			}
			SLEEP_MS(500);
		}
	}
}

void TimerSchedule::init()
{
	LOGI("Start Timer init");
	thread timerThread(TimerThread, this);
	timerThread.detach();
}

int TimerSchedule::RegisterTimer(string timerStr, TimerCallbackFunc timerCallbackFunc, int repeat)
{
	int timer = Util::ConvertStrTimeToInt(timerStr);
	return RegisterTimer(timer, timerCallbackFunc);
}

int TimerSchedule::RegisterTimer(int time, TimerCallbackFunc timerCallbackFunc, int repeat)
{
	Timer *timer = new Timer(++index, time, timerCallbackFunc, repeat);
	if (timer)
	{
		mtx.lock();
		timerList.push_back(timer);
		mtx.unlock();
		return index;
	}
	return CODE_ERROR;
}

int TimerSchedule::UnregisterTimer(int index)
{
	std::lock_guard<std::mutex> lock(mtx);

	for (auto it = timerList.begin(); it != timerList.end();)
	{
		Timer *timer = *it;
		if (timer->GetIndex() == index)
		{
			delete timer;
			it = timerList.erase(it);
		}
		else
		{
			++it;
		}
	}

	return CODE_OK;
}
