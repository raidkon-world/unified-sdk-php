<?php
declare(strict_types=1);

namespace raidkon\unified\async\exceptions;

/** Истёк timeoutMs в {@see \raidkon\unified\async\timeout()}. */
class TimeoutException extends AsyncException
{
}
