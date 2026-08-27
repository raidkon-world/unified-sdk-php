<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\async;

/**
 * Простой cooperative scheduler для {@see Fiber}: очередь готовых fiber и таймеры.
 */
final class EventLoop
{
	/** @var list<\Fiber> */
	private static array $ready = [];

	/** @var list<array{at: float, cb: callable}> */
	private static array $timers = [];

	/** @var list<callable(): void> */
	private static array $pollers = [];

	public static function pump(): void
	{
		while (self::$ready !== []) {
			self::tickOnce();
		}
	}

	public static function schedule(\Fiber $fiber): void
	{
		self::$ready[] = $fiber;
	}

	public static function defer(int $ms, callable $cb): void
	{
		$at = microtime(true) + max(0, $ms) / 1000.0;
		self::$timers[] = ['at' => $at, 'cb' => $cb];
		usort(self::$timers, static fn(array $a, array $b): int => $a['at'] <=> $b['at']);
	}

	public static function registerPoller(callable $poller): void
	{
		self::$pollers[] = $poller;
	}

	public static function unregisterPoller(callable $poller): void
	{
		self::$pollers = \array_values(\array_filter(
			self::$pollers,
			static fn(callable $registered): bool => $registered !== $poller,
		));
	}

	public static function hasWork(): bool
	{
		return self::$ready !== [] || self::$timers !== [] || self::$pollers !== [];
	}

	public static function runUntil(callable $condition): void
	{
		while (!$condition()) {
			if (!self::tickOnce()) {
				if (self::$timers !== []) {
					self::waitForNextTimer();
				} elseif (self::$pollers !== []) {
					self::runPollers();
					usleep(1000);
				} else {
					break;
				}
			}
		}
	}

	private static function tickOnce(): bool
	{
		self::fireDueTimers();
		self::runPollers();
		if (self::$ready === []) {
			return false;
		}

		$fiber = array_shift(self::$ready);
		if ($fiber->isTerminated()) {
			return true;
		}

		if (!$fiber->isStarted()) {
			$fiber->start();
		} else {
			$fiber->resume();
		}

		self::fireDueTimers();

		return true;
	}

	private static function fireDueTimers(): void
	{
		$now = microtime(true);
		while (self::$timers !== [] && self::$timers[0]['at'] <= $now + 1e-9) {
			$timer = array_shift(self::$timers);
			($timer['cb'])();
			$now = microtime(true);
		}
	}

	private static function waitForNextTimer(): void
	{
		if (self::$timers === []) {
			return;
		}

		$us = (int) max(0, (self::$timers[0]['at'] - microtime(true)) * 1_000_000);
		if ($us > 0) {
			usleep($us);
		}
	}

	private static function runPollers(): void
	{
		foreach (self::$pollers as $poller) {
			$poller();
		}
	}
}
