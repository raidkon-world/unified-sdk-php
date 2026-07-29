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

require $inc . '/fs/interfaces.inc';
require $inc . '/fs/AliasRegistry.inc';
require $inc . '/fs/Path.inc';
require $inc . '/fs/FsRegistry.inc';
require $inc . '/fs/PathInfo.inc';
require $inc . '/fs/Entity.inc';
require $inc . '/fs/iterators/ListIterator.inc';
require $inc . '/fs/iterators/FilteredIterator.inc';
require $inc . '/fs/iterators/EntitiesIterator.inc';
require $inc . '/fs/Finder.inc';

if (!\function_exists('raidkon\unified\fs\handler\path\absolute')) {
	require \dirname(__DIR__) . '/ufsr/HandlerPolyfill.inc';
}

require $inc . '/stream/bootstrap.inc';
require $inc . '/polyfill/fs/invoke.inc';
