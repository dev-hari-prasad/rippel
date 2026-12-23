# Ripple Browser Go sidecar orchestrator.
#
#   make verify   go vet + race tests + build (the AGENTS.md verification gate)
#   make build    host binary at bin/ripple-orchestrator
#   make release  static darwin/arm64 binary at bin/ripple-orchestrator-darwin-arm64

BIN      := bin/ripple-orchestrator
PKG      := ./cmd/ripple-orchestrator
VERSION  ?= $(shell git describe --tags --always --dirty 2>/dev/null || echo dev)
LDFLAGS  := -s -w -X main.version=$(VERSION)

.PHONY: all verify vet test build release run clean

all: verify build

verify: vet test
	go build ./...

vet:
	go vet ./...

test:
	go test -race ./...

build:
	CGO_ENABLED=0 go build -trimpath -ldflags '$(LDFLAGS)' -o $(BIN) $(PKG)

release:
	CGO_ENABLED=0 GOOS=darwin GOARCH=arm64 go build -trimpath -ldflags '$(LDFLAGS)' -o $(BIN)-darwin-arm64 $(PKG)

run: build
	./$(BIN)

clean:
	rm -rf bin
