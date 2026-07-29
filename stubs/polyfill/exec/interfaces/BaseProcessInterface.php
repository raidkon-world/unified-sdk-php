<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\exec\interfaces;

/**
 * Контракт lifecycle virtual process resource (зеркало {@see BaseStreamInterface}).
 */
interface BaseProcessInterface
{
	/** proc_close / kill уже завершили процесс? */
	public function isClosed(): bool;

	/**
	 * Вызывать ли {@see close()} при уничтожении virtual resource (GC).
	 *
	 * {@code false} после явного {@see proc_close()}.
	 */
	public function shouldCloseHandlerWhenResourceCloses(): bool;

	/**
	 * Освобождать ли handler в C resource dtor после {@see proc_close()}.
	 *
	 * {@code false} для embed: pipe stream resources ещё живы.
	 */
	public function shouldReleaseHandlerWhenResourceDestroyed(): bool;
}
