<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\fs;

/** Недостаточно прав для операции (chmod/chown/chgrp и т.п.). */
class PermissionException extends Exception
{
}
