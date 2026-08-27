<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream\interfaces;


if (\interface_exists(__NAMESPACE__ . '\\NativeBackedStreamInterface', false)) {
	return;
}
/**
 * Мост между unified handler и нативными функциями PHP для работы с потоками.
 *
 * Реализуется, когда handler должен быть доступен снаружи как PHP {@see \resource}
 * — для {@see fread()}, {@see fwrite()}, {@see stream_get_contents()},
 * {@see stream_select()}, массивов {@see proc_open()} и т.п.
 *
 * {@see getNativeResource()} возвращает **unified resource** ({@see \raidkon\unified\polyfill\stream\createResource()}
 * на этом handler), а не внутренний backing fd. Внутренний fd наружу не отдаётся.
 *
 * C-слой ({@see php_stream_ops}) этот метод **не вызывает** — read/write идут через handler.
 * Для {@see stream_select()} C создаёт виртуальный poll-fd и перед select вызывает
 * {@see isReadableForSelect()}, {@see isWritableForSelect()}, {@see isExceptForSelect()}.
 *
 * Handler, которому снаружи resource не нужен, реализует только
 * {@see BaseStreamInterface} (или Stream/Socket/Directory).
 */
interface NativeBackedStreamInterface
{
	/**
	 * Unified resource для нативных PHP-функций.
	 *
	 * Лениво создаётся через {@see \raidkon\unified\polyfill\stream\createResource()} при первом вызове.
	 *
	 * @return \resource|null unified resource или {@code null}, если поток закрыт / resource создать нельзя
	 */
	public function getNativeResource(): mixed;
}
