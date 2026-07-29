<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\exec;

/** Операция над уже завершённым {@see \raidkon\unified\exec\interfaces\ExecuteProcessInterface}. */
class ProcessClosedException extends Exception
{
}
