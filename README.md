# Ripple Browser 🌊

> I wanted to know how browsers work. A normal person would have read a blog post.

This is an **experiment**. I'm poking at Chromium to learn how browsers work, and this repo is the crime scene.

It is not a startup. It is not a Chrome killer. Chrome is fine. Chrome doesn't know I exist.

It's not here to impress anyone either. If you're impressed anyway, please look at the code a bit longer. It'll pass.

## What is it, technically?

A browser built on [Helium](https://github.com/imputnet/helium), which is built on Chromium, which is built on the tears of everyone who ever tried to compile Chromium.

On top of that, I'm trying to give coding agents (Claude Code, Antigravity, OpenCode, Codex) a home inside the browser. Mostly to find out what happens.

## What's in the box

```text
.
├── core/            # Helium's Chromium patches, plus my own C++. Here be dragons.
├── platforms/macos/ # Turns all of this into a Mac app. In theory.
├── agent-ui/        # The side panel. The part with buttons.
├── orchestrator/    # Talks to the coding agents so I don't have to.
└── .github/         # Makes someone else's computer do the compiling.
```

My own C++ lives in [`core/chromium/chrome/browser/ripple/`](core/chromium/chrome/browser/ripple/). Most of the really clever stuff in `core/` and `platforms/` is Helium's. If something there looks brilliant, that's them. If it looks confused, hi.

## Should I use this as my browser?

No.

## But what if I...

No. It has a password vault that I'm building *to learn how password vaults work*. Read that sentence again, slowly, and keep your real passwords far away from it.

## Things you can run without buying a new hard drive

The side panel:

```sh
cd agent-ui
npm install
npm run dev
```

The orchestrator's tests:

```sh
cd orchestrator
npm install
npm test
```

## Building the whole browser

You'll need a Mac, Xcode, about **100 GB** of free disk space, and nowhere to be.

The steps are in [platforms/macos/docs/building.md](platforms/macos/docs/building.md). I'd rather let [GitHub Actions](.github/workflows/build.yml) suffer through it.

<details>
<summary>Note to future me: how to pull in new Helium changes</summary>

`core/` is a `git subtree` of Helium. You will forget this. You always forget this.

```sh
git remote add helium-upstream https://github.com/imputnet/helium.git   # first time only
git fetch helium-upstream main
git subtree pull --prefix=core helium-upstream main --squash
```

</details>

## FAQ

**Is it finished?**
Is any browser?

**Is there a roadmap?**
Learn a thing. Break a thing. Learn why it broke. Repeat. There's also a [`plans/`](plans/) folder, for when I want to feel organized.

**So a browser called Ripple must have nice ripple effects?**
It ships with a patch called [`disable-ink-ripple-effect.patch`](core/patches/helium/ui/disable-ink-ripple-effect.patch). It does what it says. I'm leaving it.

**The repo is called "rippel" though.**
Yes.

**Can I contribute?**
Sure! If you know how browsers work, open an issue and tell me what I got wrong. That's the whole point.

## Thanks

To [Helium](https://github.com/imputnet/helium), [ungoogled-chromium](https://github.com/ungoogled-software/ungoogled-chromium) and Chromium, for doing the hard 99.9%. Their licenses are in [`core/`](core/) and [`platforms/macos/`](platforms/macos/).
