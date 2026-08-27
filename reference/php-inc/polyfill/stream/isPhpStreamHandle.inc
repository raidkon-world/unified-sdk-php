<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream;


if (\function_exists(__NAMESPACE__ . '\\isPhpStreamHandle')) {
	return;
}
/** @see ResourceStream::isPhpStreamHandle() */
function isPhpStreamHandle(mixed $handle): bool
{
	return ResourceStream::isPhpStreamHandle($handle);
}
