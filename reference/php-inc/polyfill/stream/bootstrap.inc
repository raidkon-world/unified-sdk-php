<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream;

if (!\function_exists(__NAMESPACE__ . '\\registerStreamWrapper')) {
	function registerStreamWrapper(): void
	{
		if (\in_array('raidkonunified', \stream_get_wrappers(), true)) {
			return;
		}

		\stream_wrapper_register('raidkonunified', StreamWrapper::class);
	}
}

registerStreamWrapper();
