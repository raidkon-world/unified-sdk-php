<?php
declare(strict_types=1);

$inc = \dirname(__DIR__, 2) . '/src/inc';

require $inc . '/exceptions/exceptions.inc';
require $inc . '/exceptions/fs/Exception.php';

foreach (\glob($inc . '/exceptions/fs/*.php') ?: [] as $file) {
	if (\basename($file) === 'Exception.php') {
		continue;
	}
	require_once $file;
}

if (!\function_exists('raidkon\unified\fs\handler\path\absolute')) {
	require __DIR__ . '/HandlerPolyfill.inc';
}

require $inc . '/fs/interfaces.inc';
require $inc . '/fs/AliasRegistry.inc';
require $inc . '/fs/Path.inc';
require $inc . '/fs/FsRegistry.inc';
require $inc . '/fs/PathInfo.inc';
require $inc . '/fs/Entity.inc';
require $inc . '/fs/iterators/ListIterator.inc';
require $inc . '/fs/iterators/FilteredIterator.inc';
require $inc . '/stream/bootstrap.inc';
require $inc . '/fs/provider/ufsr/bootstrap.inc';
