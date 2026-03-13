#include "UserTask.h"
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t g_scheduler_mutex;

typedef struct US_Task
{
    loop_handler_t handler;
    void *param;

    uint32_t interval;
    uint32_t next_tick;

    struct US_Task *next;
    struct US_Task *prev;

    bool used;
} US_Task;

static US_Task g_task_pool[MAX_LOOP_HANDLERS];

static US_Task *g_free_list = NULL;
static US_Task *g_task_list = NULL;

uint32_t get_time_ms()
{
    return xTaskGetTickCount() * portTICK_PERIOD_MS;
}

bool is_due_time(uint32_t now, uint32_t next)
{
    return ((now - next) < 0x80000000U);
}

void loop_registry_init()
{
    g_free_list = NULL;
    g_task_list = NULL;

    for(int i=0;i<MAX_LOOP_HANDLERS;i++)
    {
        g_task_pool[i].used = false;

        g_task_pool[i].next = g_free_list;
        g_free_list = &g_task_pool[i];
    }
    g_scheduler_mutex = xSemaphoreCreateMutex();
}

static US_Task* alloc_task()
{
    if(!g_free_list)
        return NULL;

    US_Task *t = g_free_list;

    g_free_list = g_free_list->next;

    t->used = true;
    t->next = NULL;
    t->prev = NULL;

    return t;
}

static void free_task(US_Task *t)
{
    t->used = false;

    t->next = g_free_list;

    g_free_list = t;
}

bool register_task(loop_handler_t handler,
                   void *param,
                   uint32_t interval,
                   uint32_t delay)
{
    if(!handler)
        return false;

    xSemaphoreTake(g_scheduler_mutex, portMAX_DELAY);
    US_Task *t = alloc_task();

    if(!t)
        return false;

    t->handler = handler;
    t->param = param;
    t->interval = interval;
    t->next_tick = get_time_ms() + delay;

    t->next = g_task_list;

    if(g_task_list)
        g_task_list->prev = t;

    g_task_list = t;
    xSemaphoreGive(g_scheduler_mutex);

    return true;
}

static void remove_task(US_Task *t)
{
    xSemaphoreTake(g_scheduler_mutex, portMAX_DELAY);
    if(t->prev)
        t->prev->next = t->next;
    else
        g_task_list = t->next;

    if(t->next)
        t->next->prev = t->prev;

    free_task(t);
    xSemaphoreGive(g_scheduler_mutex);
}

bool unregister_task(loop_handler_t handler)
{
    if(!handler)
        return false;

    xSemaphoreTake(g_scheduler_mutex, portMAX_DELAY);
    US_Task *t = g_task_list;

    while(t)
    {
        if(t->handler == handler)
        {
            // remove_task(t);
            t -> used = false;
            xSemaphoreGive(g_scheduler_mutex);
            return true;
        }

        t = t->next;
    }
    xSemaphoreGive(g_scheduler_mutex);
    return false;
}

void run_loop()
{
    US_Task *t = g_task_list;

    while(t)
    {
        US_Task *next = t->next;
        if(!t->used)
        {
            remove_task(t);
            t = next;
            continue;
        }
        uint32_t now = get_time_ms();
        if(t->handler && is_due_time(now, t->next_tick))
        {
            int keep = t->handler(t->param);

            if(keep)
            {
                t->next_tick = now + t->interval;
            }
            else
            {
                remove_task(t);
            }
        }

        t = next;
    }
}