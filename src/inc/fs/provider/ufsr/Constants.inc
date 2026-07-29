<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final class Constants
{
	public const MAGIC = 'UFSR';
	public const FORMAT_VERSION = 2;
	public const SUPERBLOCK_SIZE = 56;
	public const CLUSTERS_OFFSET = 56;
	public const FREE_LIST_REGION_SIZE = 8_388_608;
	public const PACK_MOUNT = '/container/app';

	public const PAGE_TYPE_DIR = 0;
	public const PAGE_TYPE_FILE = 1;
	public const PAGE_TYPE_SYMLINK = 2;

	public const CHILD_TYPE_DIR = 0;
	public const CHILD_TYPE_FILE = 1;
	public const CHILD_TYPE_SYMLINK = 2;

	public const TYPE_INDEX_SORTED_HASH = 0;

	public const BUCKET_SIZE = 16;
	public const FREE_RANGE_SIZE = 16;
	public const INDEX_HEADER_SIZE = 36;

	public const CHILD_FIXED_SIZE = 47;

	public const DEFAULT_CLUSTERS = '8.16;2.4';
}
