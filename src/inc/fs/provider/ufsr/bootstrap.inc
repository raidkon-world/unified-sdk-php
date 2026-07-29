<?php
declare(strict_types=1);

/** Подключение всех модулей UFSR v2 (без autoload). */
(function (): void {
	$dir = \dirname(__FILE__);
	$files = [
		'Constants.inc',
		'Wire.inc',
		'Superblock.inc',
		'ClustersBlock.inc',
		'InternalPath.inc',
		'PathHasher.inc',
		'Image.inc',
		'PageLayout.inc',
		'ChildRecord.inc',
		'DirectoryReader.inc',
		'IndexBuckets.inc',
		'IndexReader.inc',
		'PathResolver.inc',
		'PayloadReader.inc',
		'ResolvedEntry.inc',
		'FreeList.inc',
		'DirectoryWriter.inc',
		'IndexWriter.inc',
		'PayloadWriter.inc',
		'ImageMutator.inc',
		'PackSession.inc',
		'EntityInfo.inc',
		'ContentStream.inc',
		'ImagePacker.inc',
		'UfsrFs.inc',
	];
	foreach ($files as $file) {
		require_once $dir . '/' . $file;
	}
})();
