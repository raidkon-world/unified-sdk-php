<?php
declare(strict_types=1);

require_once __DIR__ . '/../require_extension.php';

raidkon_unified_tests_require_extension('raidkon\\unified\\fs\\Path');

$hosts = '/etc/hosts';

if (!raidkon\unified\polyfill\fs\file_exists($hosts)) {
	fwrite(STDERR, "polyfill file_exists({$hosts}) должен вернуть true\n");
	exit(1);
}

$native = raidkon\unified\fs\handler\registry\native();
if (!is_object($native)) {
	fwrite(STDERR, "registry\\native() должен вернуть объект\n");
	exit(1);
}

$entity = raidkon\unified\fs\Path::of($hosts)->entity();
if (!method_exists($entity, 'getContent')) {
	fwrite(STDERR, "Entity::getContent() должен быть объявлен\n");
	exit(1);
}

$content = raidkon\unified\polyfill\fs\file_get_contents($hosts);
if (!is_string($content) || $content === '') {
	fwrite(STDERR, "polyfill file_get_contents({$hosts}) вернул пустой результат\n");
	exit(1);
}

echo "ok\n";
