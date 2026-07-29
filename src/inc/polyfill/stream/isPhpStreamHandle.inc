<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream;

/** @see ResourceStream::isPhpStreamHandle() */
function isPhpStreamHandle(mixed $handle): bool
{
	return ResourceStream::isPhpStreamHandle($handle);
}
