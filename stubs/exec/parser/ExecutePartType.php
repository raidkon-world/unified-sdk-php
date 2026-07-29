<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser;

enum ExecutePartType
{
	case OPERATOR;
	case COMMAND;
	case COMBINATE;
}
