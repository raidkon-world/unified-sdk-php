<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser\php;

use raidkon\unified\exec\interfaces\ParseCommandInterface;
use raidkon\unified\exec\parser\ExecuteCommand;

final class ParserCommand implements ParseCommandInterface
{
	public function isOwn(ExecuteCommand $cmd): bool
	{
		if (\getenv('RAIDKON_DEBUG_IS_PHP_BINARY') === '1') {
			\fwrite(
				\STDERR,
				\sprintf(
					"[ParserCommand::isOwn] exec=%s real_exec=%s argv=%s raw=%s\n",
					\var_export($cmd->exec, true),
					\var_export($cmd->real_exec, true),
					\var_export($cmd->argv, true),
					\var_export($cmd->raw, true),
				),
			);
		}

		if (self::isShellBinary($cmd->exec) || self::isShellBinary($cmd->real_exec)) {
			return false;
		}

		return self::isPhpBinary($cmd->real_exec) || self::isPhpBinary($cmd->exec);
	}

	public function parseCmd(ExecuteCommand $cmd): ExecuteCommand
	{
		return new Command($cmd->raw);
	}

	private static function isPhpBinary(string $name): bool
	{
		if ($name === '' || self::isShellBinary($name)) {
			return false;
		}

		$base = \basename($name);
		$result = false;
		$reason = '';

		if ($name === PHP_BINARY) {
			$result = true;
			$reason = 'name===PHP_BINARY';
		} elseif ($base === 'php') {
			$result = true;
			$reason = 'basename===php';
		} elseif (\str_ends_with($base, '-php')) {
			$result = true;
			$reason = 'basename ends with -php';
		} elseif (\preg_match('/^php\d/', $base) === 1) {
			$result = true;
			$reason = 'basename matches phpN';
		}

		if (\getenv('RAIDKON_DEBUG_IS_PHP_BINARY') === '1') {
			\fwrite(
				\STDERR,
				\sprintf(
					"[ParserCommand::isPhpBinary] name=%s PHP_BINARY=%s basename=%s result=%s reason=%s\n",
					\var_export($name, true),
					\var_export(PHP_BINARY, true),
					\var_export($base, true),
					\var_export($result, true),
					$reason !== '' ? $reason : 'no match',
				),
			);
		}

		return $result;
	}

	private static function isShellBinary(string $name): bool
	{
		$base = \basename($name);

		return \in_array($base, ['sh', 'bash', 'dash', 'zsh', 'ksh', 'ash', 'csh', 'tcsh'], true);
	}
}
