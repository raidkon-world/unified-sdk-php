--TEST--
extension raidkon_unified is loaded
--EXTENSIONS--
raidkon_unified
--FILE--
<?php
echo extension_loaded('raidkon_unified') ? 'yes' : 'no';
?>
--EXPECT--
yes
