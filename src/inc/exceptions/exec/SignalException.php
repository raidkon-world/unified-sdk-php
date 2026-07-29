<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\exec;

/** Не удалось послать сигнал процессу ({@see \raidkon\unified\exec\interfaces\ExecuteProcessInterface::kill}). */
class SignalException extends Exception
{
}
