//go:build !windows

// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without
// the author's written consent. See AI-POLICY.md.
package main

import "os/exec"

func openBrowser(url string) { exec.Command("xdg-open", url).Start() }
func openFolder(dir string)  { exec.Command("xdg-open", dir).Start() }
func gameRunning() bool      { return false }
func launchGame() error      { c := exec.Command(gp("soh.exe")); c.Dir = gameDir; return c.Start() }
