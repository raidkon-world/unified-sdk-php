<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

/**
 * Состояние дочернего процесса (портативная шкала, не сырой proc_get_status).
 */
enum ProcessState: int
{
	case Unknown = 0;
	case Running = 1;
	case Stopped = 2;
	case Signaled = 3;
	case Exited = 4;
}
