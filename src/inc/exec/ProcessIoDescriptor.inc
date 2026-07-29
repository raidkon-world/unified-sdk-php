<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

/** Дескриптор IO для controlled process spawn ({@see NativeProxy::run()}). */
interface ProcessIoDescriptorInterface
{
}

/** pipe-дескриптор proc_open (stdin/stdout/stderr). */
final readonly class ProcessPipeDescriptor implements ProcessIoDescriptorInterface
{
	public function __construct(public string $mode)
	{
	}
}

/** file-дескриптор proc_open. */
final readonly class ProcessFileDescriptor implements ProcessIoDescriptorInterface
{
	public function __construct(public string $path, public string $mode)
	{
	}
}

/** redirect-дескриптор proc_open. */
final readonly class ProcessRedirectDescriptor implements ProcessIoDescriptorInterface
{
	public function __construct(public int $targetFd)
	{
	}
}
