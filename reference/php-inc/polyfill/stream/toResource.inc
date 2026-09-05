<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream;


if (\function_exists(__NAMESPACE__ . '\\toResource')) {
	return;
}
use raidkon\unified\exceptions\fs\Exception as FsException;
use raidkon\unified\polyfill\stream\interfaces\DirectoryStreamInterface;
use raidkon\unified\stream\interfaces\StreamInterface;
use raidkon\unified\polyfill\stream\interfaces\NativeBackedStreamInterface;
use raidkon\unified\polyfill\stream\ResourceStream;
use raidkon\unified\polyfill\stream\ProxyNativeStream;
use raidkon\unified\stream\ProxyStream;

use function raidkon\unified\polyfill\stream\createResource;

/**
 * Приводит stream handler или нативный resource к unified/PHP resource.
 *
 * @return \resource
 */
function toResource(mixed $res): mixed
{
	if (ResourceStream::isPhpStreamHandle($res)) {
		return $res;
	}

	if ($res instanceof ResourceStream) {
		return createResource($res);
	}

	if ($res instanceof NativeBackedStreamInterface) {
		return $res->getNativeResource();
	}

	if ($res instanceof ProxyStream) {
		return createResource(ProxyNativeStream::of($res));
	}

	if ($res instanceof StreamInterface) {
		return createResource(ProxyNativeStream::of($res));
	}

	if ($res instanceof DirectoryStreamInterface) {
		return createResource($res);
	}

	throw new FsException(
		'toResource(): expected resource, NativeBackedStreamInterface, StreamInterface or DirectoryStreamInterface, '
		. \get_debug_type($res) . ' given',
	);
}
