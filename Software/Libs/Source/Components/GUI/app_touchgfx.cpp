/**
  ******************************************************************************
  * File Name          : app_touchgfx.cpp
  ******************************************************************************
  * This file was created by TouchGFX Generator 4.23.0. This file is only
  * generated once! Delete this file from your project and re-generate code
  * using STM32CubeMX or change this file manually to update it.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2024 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */

/* Includes ------------------------------------------------------------------*/
#include "app_touchgfx.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "crc.h"
#include "FreeRTOS.h"
#include "task.h"
#include "cmsis_os2.h"
/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/

/* USER CODE BEGIN PD */
#include <touchgfx/hal/OSWrappers.hpp>
#include "OS.hpp"
#include "FramePacer.hpp"

// Every frame handed out is logged at debug, which is a line or two a second on
// a screen that is doing nothing. Raise this to LOG_LEVEL_DEBUG to watch the
// pacing; at info the calls compile away and the lines stay for the next time.
#define LOG_MODULE_PRX      "app_touchgfx"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "Logger.h"
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
#define skGuiThreadStackSizeW (4*1024)
static osThreadId_t taskHandle;
static uint32_t taskBuffer[skGuiThreadStackSizeW];
static StaticTask_t taskControlBlock;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
extern "C" void touchgfx_init(void);
extern "C" void touchgfx_components_init(void);
extern "C" void touchgfx_taskEntry(void);

/* USER CODE BEGIN PFP */
// Generate frame update events

// How many frames and when is FramePacer's; this is the three things it asks
// for, and the beat they are asked of.

static const uint32_t skFramePeriodMs = 1000 / 10;

/// Frames a run hands out.
static const uint32_t skRunFrames = 10;

static void FrameSync();

/**
 * The periodic beat FramePacer starts and stops: a pass every frame period
 * while it runs, none while it is stopped.
 *
 * A thread of its own above osPriorityNormal rather than a software timer,
 * because the timer daemon runs below every other thread: whenever the
 * threads at osPriorityNormal are busy for a while together (opening Glances
 * loads a service for every glance app), the daemon does not run, and the
 * screen gets no frame until they are done. A pass is only a few atomic
 * operations and a hand-off to the GUI thread, so running it above them
 * costs them nothing worth measuring.
 *
 * Stopping takes effect at the next pass, which does nothing; starting wakes
 * the thread, and its first pass is a period later, as a timer's would be.
 * start() and stop() may be called from any thread, and from an interrupt.
 */
class FrameBeat {
public:
    bool init()
    {
        return mThread.init("FrameBeat", this, &FrameBeat::thread, osPriorityAboveNormal);
    }

    void start()
    {
        mRunning.store(true);
        mThread.flagsSet(kWake);
    }

    void stop()
    {
        mRunning.store(false);
    }

private:
    static constexpr uint32_t kWake = 1u;

    void thread()
    {
        const uint32_t period = pdMS_TO_TICKS(skFramePeriodMs);
        uint32_t next = osKernelGetTickCount() + period;
        for (;;) {
            if (!mRunning.load()) {
                // A wake left over from a start() while running returns at
                // once and finds it still stopped, so it waits again.
                osThreadFlagsWait(kWake, osFlagsWaitAny, osWaitForever);
                next = osKernelGetTickCount() + period;
                continue;
            }
            osDelayUntil(next);

            // Passes stay a period apart: a beat that fell behind starts
            // again from now rather than catching up with passes in a row,
            // which would hand the GUI a frame in the middle of the last one.
            const uint32_t now = osKernelGetTickCount();
            next += period;
            if (static_cast<int32_t>(next - now) <= 0) {
                next = now + period;
            }

            if (mRunning.load()) {
                FrameSync();
            }
        }
    }

    // Room for the debug lines a pass can log (see LOG_MODULE_LEVEL above).
    OS::Thread<FrameBeat, 2048> mThread;
    std::atomic<bool> mRunning { false };
};

static FrameBeat sFrameBeat;

struct FrameEffects {
    void signalFrame() { touchgfx::OSWrappers::signalVSync(); }
    void startTimer()  { sFrameBeat.start(); }
    void stopTimer()   { sFrameBeat.stop(); }
};

static FrameEffects sFrameEffects;
static FramePacer<FrameEffects> sPacer(sFrameEffects, skRunFrames);

static void FrameSync()
{
    if (sPacer.onPass()) {
        LOG_DEBUG("Frames done\n");
    }
}

/* USER CODE END PFP */

/**
 * PreOS Initialization function
 */
void MX_TouchGFX_PreOSInit(void)
{
}

/**
 * Initialize TouchGFX application
 */
void MX_TouchGFX_Init(void)
{
    // Required for TouchGFX
    MX_CRC_Init();

    // Calling forward to touchgfx_init in C++ domain
    touchgfx_components_init();
    touchgfx_init();

    sFrameBeat.init();
    sFrameBeat.start();

    // Creation of TouchGFXTask
    const osThreadAttr_t kEvtTaskAttributes = {
           .name = "TouchGFX",
           .cb_mem = &taskControlBlock,
           .cb_size = sizeof(taskControlBlock),
           .stack_mem = &taskBuffer[0],
           .stack_size = sizeof(taskBuffer),
           .priority = (osPriority_t) osPriorityNormal
    };
    taskHandle = osThreadNew(TouchGFX_Task, NULL, &kEvtTaskAttributes);

}

/**
 * TouchGFX application entry function
 */
void MX_TouchGFX_Process(void)
{
    // Calling forward to touchgfx_taskEntry in C++ domain
    touchgfx_taskEntry();
}

/**
 * TouchGFX application thread
 */
void TouchGFX_Task(void* argument)
{
    // Calling forward to touchgfx_taskEntry in C++ domain
    touchgfx_taskEntry();
}

void TouchGFX_EnableLowFrameRate(bool enable)
{
    if (sPacer.setLowRate(enable)) {
        LOG_DEBUG("Frame beat %s\n", enable ? "stopped" : "started");
    }
}

void TouchGFX_ForceFrame()
{
    if (sPacer.forceRun()) {
        LOG_DEBUG("Frames owed: %u\n", static_cast<unsigned>(skRunFrames));
    }
}

void TouchGFX_RequestFrame()
{
    if (sPacer.requestOne()) {
        LOG_DEBUG("Frame owed\n");
    }
}

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
