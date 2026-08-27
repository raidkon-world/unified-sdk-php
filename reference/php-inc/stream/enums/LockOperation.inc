<?php
declare(strict_types=1);

namespace raidkon\unified\stream\enums;


if (\enum_exists(__NAMESPACE__ . '\\LockOperation', false)) {
	return;
}
/**
 * Операции блокировки потока для {@see \raidkon\unified\stream\interfaces\StreamInterface::lock()}.
 *
 * Значения unified API; маппинг на {@see flock()} — в реализации / C-слое.
 */
enum LockOperation: string
{
	case Shared = 'shared';
	case Exclusive = 'exclusive';
	case SharedNonBlocking = 'shared_non_blocking';
	case ExclusiveNonBlocking = 'exclusive_non_blocking';
}
