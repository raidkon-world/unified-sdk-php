<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

/**
 * Нормализованная шкала scheduler priority (портативный контракт для всех языков / ОС).
 *
 * C-runtime маппит уровни на nice/setpriority (Unix), SetPriorityClass (Windows) и т.д.
 * Значения enum — не «сырой» nice и не произвольный int.
 */
enum SchedulerPriority: int
{
	case Lowest = -2;
	case Low = -1;
	case Normal = 0;
	case High = 1;
	case Highest = 2;
}
