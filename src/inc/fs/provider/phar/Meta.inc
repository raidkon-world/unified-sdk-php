<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\phar;

use raidkon\unified\exceptions\RuntimeException;

/**
 * Метаданные phar: тип (file/dir), mode, uid/gid — JSON внутри phar-архива.
 */
if (!\class_exists(__NAMESPACE__ . '\\Meta', false)) {
final class Meta
{
	public const VERSION = 1;
	public const DEFAULT_ALIAS = 'app';
	/** @internal Служебный файл внутри phar, не mount-path. */
	public const INTERNAL_PATH = '.zetep-meta.json';

	private string $pharFile;
	/** @var array<string, mixed> */
	private array $data;

	/** @param array<string, mixed> $data */
	public function __construct(string $pharFile, array $data = [])
	{
		$this->pharFile = $pharFile;
		$this->data = $data !== [] ? $data : $this->defaultData();
	}

	public static function load(string $pharFile): self
	{
		if ($pharFile === '' || !\is_file($pharFile)) {
			return new self($pharFile);
		}

		try {
			$phar = new \Phar($pharFile);
			if (!$phar->offsetExists(self::INTERNAL_PATH)) {
				return new self($pharFile);
			}

			$raw = $phar[self::INTERNAL_PATH]->getContent();
			if ($raw === false || $raw === '') {
				return new self($pharFile);
			}

			/** @var array<string, mixed>|null $decoded */
			$decoded = \json_decode($raw, true);
			if (!\is_array($decoded)) {
				throw new RuntimeException('invalid phar meta json in: ' . $pharFile);
			}

			return new self($pharFile, $decoded);
		} catch (\PharException) {
			return new self($pharFile);
		}
	}

	public function getPharFile(): string
	{
		return $this->pharFile;
	}

	public function setPharFile(string $pharFile): void
	{
		$this->data['phar'] = $pharFile;
	}

	public function setAlias(string $alias): void
	{
		$this->data['alias'] = $alias;
	}

	public function setAllowWrite(bool $allow): void
	{
		$this->data['allowWrite'] = $allow;
	}

	public function getAllowWrite(): bool
	{
		return (bool) ($this->data['allowWrite'] ?? false);
	}

	public function setAutoSave(bool $auto): void
	{
		$this->data['autoSave'] = $auto;
	}

	public function getAutoSave(): bool
	{
		return ($this->data['autoSave'] ?? true) !== false;
	}

	public function setChmodDefault(int $mode): void
	{
		$this->data['defaults']['fileMode'] = $mode & 07777;
	}

	public function setDirChmodDefault(int $mode): void
	{
		$this->data['defaults']['dirMode'] = $mode & 07777;
	}

	/** @param array<int, string> $uidToUser @param array<int, string> $gidToGroup */
	public function setChownDefault(array $uidToUser, array $gidToGroup): void
	{
		$this->data['defaults']['uidMap'] = $uidToUser;
		$this->data['defaults']['gidMap'] = $gidToGroup;
		if ($uidToUser !== []) {
			$this->data['defaults']['uid'] = (int) \array_key_first($uidToUser);
			$this->data['defaults']['user'] = (string) \reset($uidToUser);
		}
		if ($gidToGroup !== []) {
			$this->data['defaults']['gid'] = (int) \array_key_first($gidToGroup);
			$this->data['defaults']['group'] = (string) \reset($gidToGroup);
		}
	}

	public function recordFile(string $internalPath, int $mode, int $uid, int $gid, ?string $user = null, ?string $group = null, ?int $sizeBytes = null): void
	{
		$internalPath = self::normInternal($internalPath);
		$this->ensureParentDirsForInternal($internalPath);
		$entry = [
			'type' => 'file',
			'mode' => $mode & 07777,
			'uid' => $uid,
			'gid' => $gid,
			'user' => $user ?? (string) ($this->data['defaults']['user'] ?? 'root'),
			'group' => $group ?? (string) ($this->data['defaults']['group'] ?? 'root'),
		];
		if ($sizeBytes !== null) {
			$entry['size'] = $sizeBytes;
		}
		$this->data['entries'][$internalPath] = $entry;
	}

	public function recordDir(string $internalPath, int $mode, int $uid, int $gid, ?string $user = null, ?string $group = null): void
	{
		$internalPath = self::normInternal($internalPath);
		if ($internalPath !== '') {
			$this->ensureParentDirsForInternal($internalPath);
		}
		$this->data['entries'][$internalPath] = [
			'type' => 'dir',
			'mode' => $mode & 07777,
			'uid' => $uid,
			'gid' => $gid,
			'user' => $user ?? (string) ($this->data['defaults']['user'] ?? 'root'),
			'group' => $group ?? (string) ($this->data['defaults']['group'] ?? 'root'),
		];
	}

	public function recordLink(string $internalPath, string $target, int $mode, int $uid, int $gid, ?string $user = null, ?string $group = null): void
	{
		$internalPath = self::normInternal($internalPath);
		$this->ensureParentDirsForInternal($internalPath);
		$this->data['entries'][$internalPath] = [
			'type' => 'link',
			'target' => $target,
			'mode' => $mode & 07777,
			'uid' => $uid,
			'gid' => $gid,
			'user' => $user ?? (string) ($this->data['defaults']['user'] ?? 'root'),
			'group' => $group ?? (string) ($this->data['defaults']['group'] ?? 'root'),
		];
	}

	/** @return array<string, mixed>|null */
	public function getEntry(string $internalPath): ?array
	{
		$internalPath = self::normInternal($internalPath);

		return $this->data['entries'][$internalPath] ?? null;
	}

	public function hasChildren(string $internalPath): bool
	{
		$internalPath = self::normInternal($internalPath);
		$prefix = $internalPath === '' ? '' : $internalPath . '/';

		foreach (\array_keys($this->data['entries']) as $path) {
			if ($path === $internalPath) {
				continue;
			}
			if ($prefix === '') {
				if (\str_contains($path, '/')) {
					continue;
				}

				return true;
			}
			if (\str_starts_with($path, $prefix)) {
				return true;
			}
		}

		return false;
	}

	/** @return list<string> */
	public function childEntryNames(string $dirInternal): array
	{
		$dirInternal = self::normInternal($dirInternal);
		$prefix = $dirInternal === '' ? '' : $dirInternal . '/';
		$names = [];

		foreach (\array_keys($this->data['entries']) as $path) {
			if ($prefix !== '' && !\str_starts_with($path, $prefix)) {
				continue;
			}
			$rest = $prefix === '' ? $path : \substr($path, \strlen($prefix));
			if ($rest === '') {
				continue;
			}
			$name = $rest;
			if (\str_contains($rest, '/')) {
				$name = \explode('/', $rest, 2)[0];
			}
			if ($name === '') {
				continue;
			}
			$names[$name] = true;
		}

		return \array_keys($names);
	}

	public function setEntryChmod(string $internalPath, int $mode, bool $recursive = false): void
	{
		$internalPath = self::normInternal($internalPath);
		if ($recursive) {
			$prefix = $internalPath === '' ? '' : $internalPath . '/';
			foreach (\array_keys($this->data['entries']) as $path) {
				if ($path === $internalPath || ($prefix !== '' && \str_starts_with($path, $prefix))) {
					$this->data['entries'][$path]['mode'] = $mode & 07777;
				}
			}
			return;
		}

		if (!isset($this->data['entries'][$internalPath])) {
			$this->recordDir($internalPath, $mode, $this->defaultUid(), $this->defaultGid());
			return;
		}

		$this->data['entries'][$internalPath]['mode'] = $mode & 07777;
	}

	public function setEntryChown(string $internalPath, int $uid, int $gid, bool $recursive = false): void
	{
		$internalPath = self::normInternal($internalPath);
		if ($recursive) {
			$prefix = $internalPath === '' ? '' : $internalPath . '/';
			foreach (\array_keys($this->data['entries']) as $path) {
				if ($path === $internalPath || ($prefix !== '' && \str_starts_with($path, $prefix))) {
					$this->data['entries'][$path]['uid'] = $uid;
					$this->data['entries'][$path]['gid'] = $gid;
				}
			}
			return;
		}

		if (!isset($this->data['entries'][$internalPath])) {
			$this->recordFile($internalPath, $this->defaultFileMode(), $uid, $gid);
			return;
		}

		$this->data['entries'][$internalPath]['uid'] = $uid;
		$this->data['entries'][$internalPath]['gid'] = $gid;
	}

	public function removeEntry(string $internalPath): void
	{
		$internalPath = self::normInternal($internalPath);
		unset($this->data['entries'][$internalPath]);
	}

	public function resolveEntry(string $internalPath): ?array
	{
		$internalPath = self::normInternal($internalPath);
		$direct = $this->getEntry($internalPath);
		if ($direct !== null) {
			return $direct;
		}

		$parts = $internalPath === '' ? [] : \explode('/', $internalPath);
		while ($parts !== []) {
			\array_pop($parts);
			$parent = \implode('/', $parts);
			if ($parent !== '' && isset($this->data['entries'][$parent])) {
				$entry = $this->data['entries'][$parent];
				if (($entry['type'] ?? '') === 'dir') {
					return [
						'type' => 'file',
						'mode' => $this->defaultFileMode(),
						'uid' => (int) ($entry['uid'] ?? $this->defaultUid()),
						'gid' => (int) ($entry['gid'] ?? $this->defaultGid()),
						'user' => (string) ($entry['user'] ?? 'root'),
						'group' => (string) ($entry['group'] ?? 'root'),
					];
				}
			}
		}

		return null;
	}

	public function getMode(string $internalPath): int
	{
		$entry = $this->resolveEntry($internalPath);
		if ($entry !== null) {
			$mode = (int) $entry['mode'];
			return match ($entry['type'] ?? '') {
				'dir' => $mode | 040000,
				'link' => $mode | 0120000,
				default => $mode,
			};
		}

		return $this->defaultFileMode();
	}

	/** @return array{uid: int, gid: int, user: string, group: string} */
	public function getOwn(string $internalPath): array
	{
		$entry = $this->resolveEntry($internalPath);
		if ($entry !== null) {
			return [
				'uid' => (int) ($entry['uid'] ?? $this->defaultUid()),
				'gid' => (int) ($entry['gid'] ?? $this->defaultGid()),
				'user' => (string) ($entry['user'] ?? 'root'),
				'group' => (string) ($entry['group'] ?? 'root'),
			];
		}

		return [
			'uid' => $this->defaultUid(),
			'gid' => $this->defaultGid(),
			'user' => (string) ($this->data['defaults']['user'] ?? 'root'),
			'group' => (string) ($this->data['defaults']['group'] ?? 'root'),
		];
	}

	public function saveToPhar(\Phar $phar): void
	{
		$this->data['version'] = self::VERSION;
		$json = \json_encode($this->data, \JSON_PRETTY_PRINT | \JSON_UNESCAPED_SLASHES);
		if ($json === false) {
			throw new RuntimeException('cannot encode phar meta');
		}

		$phar[self::INTERNAL_PATH] = $json . "\n";
	}

	public function save(): void
	{
		if ($this->pharFile === '') {
			throw new RuntimeException('cannot save phar meta without phar path');
		}

		$this->saveToPhar(new \Phar($this->pharFile));
	}

	/** @return array<string, mixed> */
	public function toArray(): array
	{
		return $this->data;
	}

	public function defaultFileMode(): int
	{
		return (int) ($this->data['defaults']['fileMode'] ?? 0644);
	}

	public function defaultDirMode(): int
	{
		return (int) ($this->data['defaults']['dirMode'] ?? 0755);
	}

	public function defaultUid(): int
	{
		return (int) ($this->data['defaults']['uid'] ?? 0);
	}

	public function defaultGid(): int
	{
		return (int) ($this->data['defaults']['gid'] ?? 0);
	}

	public static function normInternal(string $path): string
	{
		return \ltrim($path, '/');
	}

	/** Корень mount и все родительские каталоги для internal file/link path. */
	private function ensureParentDirsForInternal(string $internalPath): void
	{
		$this->ensureDir('');
		$parent = \dirname($internalPath);
		if ($parent === '.' || $parent === '') {
			return;
		}

		$parts = \explode('/', $parent);
		$built = '';
		foreach ($parts as $part) {
			if ($part === '' || $part === '.') {
				continue;
			}
			$built = $built === '' ? $part : $built . '/' . $part;
			$this->ensureDir($built);
		}
	}

	private function ensureDir(string $internalPath): void
	{
		$internalPath = self::normInternal($internalPath);
		if ($this->getEntry($internalPath) !== null) {
			return;
		}

		$this->data['entries'][$internalPath] = [
			'type' => 'dir',
			'mode' => $this->defaultDirMode() & 07777,
			'uid' => $this->defaultUid(),
			'gid' => $this->defaultGid(),
			'user' => (string) ($this->data['defaults']['user'] ?? 'root'),
			'group' => (string) ($this->data['defaults']['group'] ?? 'root'),
		];
	}

	/** @return array<string, mixed> */
	private function defaultData(): array
	{
		return [
			'version' => self::VERSION,
			'phar' => '',
			'alias' => self::DEFAULT_ALIAS,
			'allowWrite' => false,
			'autoSave' => true,
			'defaults' => [
				'fileMode' => 0644,
				'dirMode' => 0755,
				'uid' => 0,
				'gid' => 0,
				'user' => 'root',
				'group' => 'root',
				'uidMap' => [0 => 'root'],
				'gidMap' => [0 => 'root'],
			],
			'entries' => [],
		];
	}
}
}
