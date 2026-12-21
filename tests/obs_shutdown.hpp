#pragma once

#include <obs.h>

/* Sources are destroyed on another thread. obs_wait_for_destroy_queue() returns without waiting
 * unless audio and video are running, so wait for a task placed behind the pending destroys. */
inline void shutdownObs()
{
	obs_queue_task(OBS_TASK_DESTROY, [](void *) {}, nullptr, true);
	obs_shutdown();
}
