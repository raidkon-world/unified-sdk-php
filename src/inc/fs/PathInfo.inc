<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\PathInfoInterface;
use raidkon\unified\fs\interfaces\PathInterface;

final class PathInfo implements PathInfoInterface
{
	private readonly ?string $basename;
	private readonly ?string $extension;
	private readonly ?string $filename;
	private readonly ?string $scheme;
	private readonly ?string $host;
	private readonly ?int $port;
	private readonly ?string $user;
	private readonly ?string $password;
	private readonly bool $absolute;

	public function __construct(private readonly PathInterface $path)
	{
		$pathString = $path->getPath();
		$this->absolute = self::pathStringIsAbsolute($pathString);
		$basename = AliasRegistry::resolve(\basename($pathString));
		$this->basename = $basename !== '' ? $basename : null;

		$extension = null;
		$filename = $this->basename;
		if ($this->basename !== null) {
			$dotPos = \strrpos($this->basename, '.');
			if ($dotPos !== false && $dotPos > 0) {
				$extension = \substr($this->basename, $dotPos + 1);
				$filename = \substr($this->basename, 0, $dotPos);
			}
		}
		$this->extension = $extension;
		$this->filename = $filename;

		$parsed = \parse_url($path->getNormalize(true));
		$this->scheme = self::parsedString($parsed, 'scheme');
		$this->host = self::parsedString($parsed, 'host');
		$this->port = isset($parsed['port']) ? (int) $parsed['port'] : null;
		$this->user = self::parsedString($parsed, 'user');
		$this->password = self::parsedString($parsed, 'pass');
	}

	/** @param array<string, mixed>|false $parsed */
	private static function parsedString(array|false $parsed, string $key): ?string
	{
		if ($parsed === false || !isset($parsed[$key])) {
			return null;
		}

		$value = (string) $parsed[$key];

		return $value !== '' ? $value : null;
	}

	private static function pathStringIsAbsolute(string $path): bool
	{
		if ($path === '') {
			return false;
		}

		return \str_starts_with($path, '/')
			|| \preg_match('#^[a-zA-Z][a-zA-Z0-9+.-]*://#', $path) === 1;
	}

	public function getPath(): PathInterface
	{
		return $this->path;
	}

	public function isAbsolute(): bool
	{
		return $this->absolute;
	}

	public function getDirname(int $levels = 1): ?string
	{
		$dirname = AliasRegistry::resolve(\dirname($this->path->getPath(), $levels));

		return $dirname !== '' ? $dirname : null;
	}

	public function getBasename(): ?string
	{
		return $this->basename;
	}

	public function getExtension(): ?string
	{
		return $this->extension;
	}

	public function getFilename(): ?string
	{
		return $this->filename;
	}

	public function getScheme(): ?string
	{
		return $this->scheme;
	}

	public function getHost(): ?string
	{
		return $this->host;
	}

	public function getPort(): ?int
	{
		return $this->port;
	}

	public function getUser(): ?string
	{
		return $this->user;
	}

	public function getPassword(): ?string
	{
		return $this->password;
	}
}
