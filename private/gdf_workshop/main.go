// Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without
// the author's written consent. See AI-POLICY.md.
//
// Ganondorf Workshop: the author's private editing suite for the Play as Ganondorf mod. One .exe: it serves its page on
// this computer only (127.0.0.1) and opens it in the browser. The tuning file it edits is the game's own
// ganondorf_tuning.json, which the game re-reads while it runs, so changes show in game within half a second.
package main

import (
	"embed"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"net"
	"net/http"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"sync"
	"time"
)

//go:embed web
var webFS embed.FS

const port = 47231
const defaultGameDir = `C:\Spel\soh ganondorf multi`

var (
	gameDir  string
	lastPing = time.Now()
	pinged   bool
	mu       sync.Mutex
)

func findGameDir() string {
	if len(os.Args) > 1 {
		return os.Args[1]
	}
	if exe, err := os.Executable(); err == nil {
		d := filepath.Dir(exe)
		for _, f := range []string{"soh.exe", "ganondorf_tuning.json"} {
			if _, err := os.Stat(filepath.Join(d, f)); err == nil {
				return d
			}
		}
	}
	return defaultGameDir
}

func gp(name string) string { return filepath.Join(gameDir, name) }

func readFile(w http.ResponseWriter, path string) {
	b, err := os.ReadFile(path)
	if err != nil {
		http.Error(w, err.Error(), http.StatusNotFound)
		return
	}
	w.Header().Set("Content-Type", "text/plain; charset=utf-8")
	w.Write(b)
}

// writes through a temporary file and a rename, so the game never reads it half written
func writeAtomic(path string, data []byte) error {
	tmp := path + ".workshop-tmp"
	if err := os.WriteFile(tmp, data, 0644); err != nil {
		return err
	}
	var err error
	for i := 0; i < 20; i++ { // (the game may have it open for a moment)
		if err = os.Rename(tmp, path); err == nil {
			return nil
		}
		time.Sleep(50 * time.Millisecond)
	}
	os.Remove(tmp)
	return err
}

func backupTuning() {
	old, err := os.ReadFile(gp("ganondorf_tuning.json"))
	if err != nil {
		return
	}
	dir := gp("workshop_backups")
	os.MkdirAll(dir, 0755)
	name := "ganondorf_tuning-" + time.Now().Format("20060102-150405") + ".json"
	os.WriteFile(filepath.Join(dir, name), old, 0644)
	// keep the newest 100
	es, _ := os.ReadDir(dir)
	var names []string
	for _, e := range es {
		if strings.HasPrefix(e.Name(), "ganondorf_tuning-") {
			names = append(names, e.Name())
		}
	}
	sort.Strings(names)
	for len(names) > 100 {
		os.Remove(filepath.Join(dir, names[0]))
		names = names[1:]
	}
}

func main() {
	gameDir = findGameDir()
	url := fmt.Sprintf("http://127.0.0.1:%d/", port)
	ln, err := net.Listen("tcp", fmt.Sprintf("127.0.0.1:%d", port))
	if err != nil {
		// already open: just show it again
		openBrowser(url)
		return
	}
	sub, _ := fs.Sub(webFS, "web")
	mux := http.NewServeMux()
	mux.Handle("/", http.FileServer(http.FS(sub)))

	mux.HandleFunc("/api/state", func(w http.ResponseWriter, r *http.Request) {
		_, e1 := os.Stat(gp("ganondorf_tuning.json"))
		_, e2 := os.Stat(gp("soh.exe"))
		var mtime int64
		if st, err := os.Stat(gp("ganondorf_tuning.json")); err == nil {
			mtime = st.ModTime().UnixMilli()
		}
		json.NewEncoder(w).Encode(map[string]any{
			"gameDir": gameDir, "tuning": e1 == nil, "game": e2 == nil, "running": gameRunning(), "tuningMtime": mtime,
		})
	})
	mux.HandleFunc("/api/ping", func(w http.ResponseWriter, r *http.Request) {
		mu.Lock()
		lastPing, pinged = time.Now(), true
		mu.Unlock()
		w.Write([]byte("ok"))
	})
	mux.HandleFunc("/api/tuning", func(w http.ResponseWriter, r *http.Request) {
		switch r.Method {
		case http.MethodGet:
			readFile(w, gp("ganondorf_tuning.json"))
		case http.MethodPut:
			b, err := io.ReadAll(r.Body)
			if err != nil || len(b) < 2 {
				http.Error(w, "empty", http.StatusBadRequest)
				return
			}
			if r.URL.Query().Get("backup") == "1" {
				backupTuning()
			}
			if err := writeAtomic(gp("ganondorf_tuning.json"), b); err != nil {
				http.Error(w, err.Error(), http.StatusInternalServerError)
				return
			}
			w.Write([]byte("ok"))
		}
	})
	mux.HandleFunc("/api/keys", func(w http.ResponseWriter, r *http.Request) { readFile(w, gp("ganondorf_tuning_keys.json")) })
	mux.HandleFunc("/api/board", func(w http.ResponseWriter, r *http.Request) {
		switch r.Method {
		case http.MethodGet:
			if b, err := os.ReadFile(gp("workshop_board.json")); err == nil {
				w.Write(b)
				return
			}
			b, _ := webFS.ReadFile("web/board_seed.json")
			w.Write(b)
		case http.MethodPut:
			b, err := io.ReadAll(r.Body)
			if err != nil || !json.Valid(b) {
				http.Error(w, "bad board", http.StatusBadRequest)
				return
			}
			if err := writeAtomic(gp("workshop_board.json"), b); err != nil {
				http.Error(w, err.Error(), http.StatusInternalServerError)
				return
			}
			w.Write([]byte("ok"))
		}
	})
	mux.HandleFunc("/api/backups", func(w http.ResponseWriter, r *http.Request) {
		es, _ := os.ReadDir(gp("workshop_backups"))
		names := []string{}
		for i := len(es) - 1; i >= 0; i-- {
			if strings.HasPrefix(es[i].Name(), "ganondorf_tuning-") {
				names = append(names, es[i].Name())
			}
		}
		json.NewEncoder(w).Encode(names)
	})
	mux.HandleFunc("/api/backup", func(w http.ResponseWriter, r *http.Request) {
		name := filepath.Base(r.URL.Query().Get("name"))
		readFile(w, filepath.Join(gp("workshop_backups"), name))
	})
	mux.HandleFunc("/api/log", func(w http.ResponseWriter, r *http.Request) {
		b, err := os.ReadFile(gp(filepath.Join("logs", "Ship of Harkinian.log")))
		if err != nil {
			http.Error(w, "no log yet", http.StatusNotFound)
			return
		}
		if len(b) > 400000 {
			b = b[len(b)-400000:]
		}
		w.Header().Set("Content-Type", "text/plain; charset=utf-8")
		w.Write(b)
	})
	mux.HandleFunc("/api/launch", func(w http.ResponseWriter, r *http.Request) {
		if r.Method != http.MethodPost {
			return
		}
		if err := launchGame(); err != nil {
			http.Error(w, err.Error(), http.StatusInternalServerError)
			return
		}
		w.Write([]byte("ok"))
	})
	mux.HandleFunc("/api/folder", func(w http.ResponseWriter, r *http.Request) {
		if r.Method == http.MethodPost {
			openFolder(gameDir)
		}
	})
	mux.HandleFunc("/api/quit", func(w http.ResponseWriter, r *http.Request) {
		if r.Method == http.MethodPost {
			w.Write([]byte("bye"))
			go func() { time.Sleep(200 * time.Millisecond); os.Exit(0) }()
		}
	})

	// closes itself a while after its page is closed
	go func() {
		for {
			time.Sleep(10 * time.Second)
			mu.Lock()
			idle := pinged && time.Since(lastPing) > 45*time.Second
			mu.Unlock()
			if idle {
				os.Exit(0)
			}
		}
	}()
	go func() { time.Sleep(300 * time.Millisecond); openBrowser(url) }()
	srv := &http.Server{Handler: mux}
	if err := srv.Serve(ln); err != nil && !errors.Is(err, http.ErrServerClosed) {
		os.Exit(1)
	}
}
