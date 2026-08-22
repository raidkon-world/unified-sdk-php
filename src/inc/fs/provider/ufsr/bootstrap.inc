<?php
declare(strict_types=1);

require_once \dirname(__DIR__, 3) . '/bootstrap_safe.inc';

/** Подключение всех модулей UFSR 0.0.1 (без autoload). */
(function (): void {
	$dir = \dirname(__FILE__);
	$ns = 'raidkon\\unified\\fs\\provider\\ufsr\\';

	$files = [
		'Constants.inc' => $ns . 'Constants',
		'Wire.inc' => $ns . 'Wire',
		'Superblock.inc' => $ns . 'Superblock',
		'ClustersBlock.inc' => $ns . 'ClustersBlock',
		'InternalPath.inc' => $ns . 'InternalPath',
		'PathHasher.inc' => $ns . 'PathHasher',
		'Image.inc' => $ns . 'Image',
		'PageLayout.inc' => $ns . 'PageLayout',
		'ChildRecord.inc' => $ns . 'ChildRecord',
		'DirectoryReader.inc' => $ns . 'DirectoryReader',
		'IndexBuckets.inc' => $ns . 'IndexBuckets',
		'IndexReader.inc' => $ns . 'IndexReader',
		'PathResolver.inc' => $ns . 'PathResolver',
		'PayloadReader.inc' => $ns . 'PayloadReader',
		'ResolvedEntry.inc' => $ns . 'ResolvedEntry',
		'FreeList.inc' => $ns . 'FreeRangeList',
		'DirectoryWriter.inc' => $ns . 'DirectoryWriter',
		'IndexWriter.inc' => $ns . 'IndexWriter',
		'PayloadWriter.inc' => $ns . 'PayloadWriter',
		'ImageMutator.inc' => $ns . 'ImageMutator',
		'PackSession.inc' => $ns . 'PackSession',
		'EntityInfo.inc' => $ns . 'EntityInfo',
		'ContentStream.inc' => $ns . 'ContentStream',
		'ImagePacker.inc' => $ns . 'ImagePacker',
		'UfsrFs.inc' => $ns . 'UfsrFs',
	];

	foreach ($files as $file => $fqcn) {
		raidkon_unified_bootstrap_load_once($fqcn, static function () use ($dir, $file): void {
			require_once $dir . '/' . $file;
		});
	}
})();
