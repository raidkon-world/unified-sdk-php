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
	 {}

	public static function schedule(\Fiber $fiber): void
	 {}

	public static function defer(int $ms, callable $cb): void
	 {}

	public static function registerPoller(callable $poller): void
	 {}

	public static function unregisterPoller(callable $poller): void
	 {}

	public static function hasWork(): bool
	 {}

	public static function runUntil(callable $condition): void
	 {}

	private static function tickOnce(): bool
	 {}

	private static function fireDueTimers(): void
	 {}

	private static function waitForNextTimer(): void
	 {}

	private static function runPollers(): void
	 {}
}
