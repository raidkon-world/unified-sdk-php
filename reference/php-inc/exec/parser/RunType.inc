<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser;

enum RunType
{
	case CMD;
	case SHEBANG;
}
