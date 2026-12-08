// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without
// the author's written consent. See AI-POLICY.md.
package main

import (
	"os/exec"
	"strings"
	"syscall"
)

func hidden(c *exec.Cmd) *exec.Cmd {
	c.SysProcAttr = &syscall.SysProcAttr{HideWindow: true, CreationFlags: 0x08000000}
	return c
}

func openBrowser(url string) { hidden(exec.Command("rundll32", "url.dll,FileProtocolHandler", url)).Start() }
func openFolder(dir string)  { exec.Command("explorer", dir).Start() }

func gameRunning() bool {
	out, err := hidden(exec.Command("tasklist", "/FI", "IMAGENAME eq soh.exe", "/NH")).Output()
	return err == nil && strings.Contains(strings.ToLower(string(out)), "soh.exe")
}

func launchGame() error {
	c := exec.Command(gp("soh.exe"))
	c.Dir = gameDir
	return c.Start()
}
