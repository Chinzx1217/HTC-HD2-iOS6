#if defined(BOARD_CONFIG_QSD8250_LEO)
/*
 * Night report (IOS6LeoStandby.h, LEONIGHT): how often every task was switched
 * to and how long it ran since it began. Only reads. pid 0 is the kernel itself.
 */
extern int proc_pid(void *);
struct leo_task_run { int pid; uint32_t switches; uint64_t ns; };
unsigned int leo_task_runs(struct leo_task_run *out, unsigned int max);
unsigned int
leo_task_runs(struct leo_task_run *out, unsigned int max)
{
	unsigned int	n = 0;
	uint64_t	ran;
	task_t		task;
	thread_t	thread;

	lck_mtx_lock(&tasks_threads_lock);
	queue_iterate(&tasks, task, task_t, tasks) {
		if (n >= max)
			break;
		task_lock(task);
		if (task != kernel_task && task->bsd_info == NULL) {
			task_unlock(task);
			continue;
		}
		out[n].pid = task == kernel_task ? 0 : proc_pid(task->bsd_info);
		out[n].switches = task->c_switch;	/* threads that ended */
		ran = task->total_user_time + task->total_system_time;
		queue_iterate(&task->threads, thread, thread_t, task_threads) {
			out[n].switches += thread->c_switch;
			ran += timer_grab(&thread->user_timer);
			ran += timer_grab(&thread->system_timer);
		}
		task_unlock(task);
		absolutetime_to_nanoseconds(ran, &out[n].ns);
		n++;
	}
	lck_mtx_unlock(&tasks_threads_lock);
	return n;
}
#endif

