# Vindje

A small device that helps you find your friends at a festival, without internet. It works with LoRa, GPS and a touch screen. An app for iPhone and Android sets it up. This repo was called STKickstarter before the product had a name.

## Assets

Design files live in [`assets/`](assets/):

- [`assets/figma/`](assets/figma/) has Figma files and exported images.
- [`assets/3d/`](assets/3d/) has 3D models. The pendant case is in [`assets/3d/enclosure/`](assets/3d/enclosure/), with STL files to print.

We work on the designs together in the [Figma file](https://www.figma.com/design/ZTAxM9YLRO8PUJfTeC3x9O/SH-KickStarter?node-id=0-1). See [`assets/README.md`](assets/README.md) before you add files.

## Hardware

- [`hardware/carrier-pcb/`](hardware/carrier-pcb/) has the KiCad project and production files of the carrier board. Read its README before you order.
- [`docs/drawings/pdf/`](docs/drawings/pdf/) has the dimensioned drawings of the case, the board document and the A3 wiring poster (in Dutch). `docs/drawings/build.sh` rebuilds them.

[`CHANGELOG.md`](CHANGELOG.md) lists what changed. [`docs/decisions.md`](docs/decisions.md) lists what we decided and why.

## App

The app lives in [`frontend/`](frontend/). It's an Expo (React Native) app for iPhone and Android, in Dutch and English. The backend is [Supabase](https://supabase.com), with the database schema in [`supabase/migrations/`](supabase/migrations/).

You need Docker and [Supabase CLI](https://supabase.com/docs/guides/local-development/cli/getting-started) 3 or later for the local backend. Older versions fail on `[local_smtp]` in `supabase/config.toml`. From the repo root:

```sh
supabase start
```

This runs the backend on port 55321, so it doesn't clash with other local Supabase projects. Copy `frontend/.env.example` to `frontend/.env.local` and fill in the publishable key that `supabase status` prints. Then build and start the app. It uses Bluetooth, so it doesn't run in Expo Go or in a browser:

```sh
cd frontend
npm install
npx expo run:ios       # or run:android. Add --device for a real phone
```

After the first build `npx expo start` is enough, until a package with native code changes. A real phone can't reach `127.0.0.1`: use the IP address of your computer in `.env.local`. Simulators have no Bluetooth, so connecting a Vindje needs a real phone. Before you commit, run `npm run check`.

| Where | What |
|---|---|
| `src/app/` | The screens (Expo Router) |
| `src/components/` | Shared parts. `BoardLink.tsx` finds a Vindje and asks for its code |
| `src/lib/ble.ts` | The Bluetooth protocol |
| `src/lib/board.ts` | Writing your setup to your Vindje, and reporting it lost |
| `src/lib/state.tsx` | Your name, group and Vindje. Kept on the phone, so the app opens without internet |
| `src/lib/i18n.ts` | All texts, Dutch and English |
| `languages/` | The Bluetooth question iOS asks, in both languages |

### Invite links

[`invite/index.html`](invite/index.html) is the page behind an invite link. It shows the group and opens the app. The group name and PIN stand behind the `#`, so the server that hosts the page never sees them. The page is not online yet. When it is, put its address in `EXPO_PUBLIC_INVITE_PAGE` in `frontend/eas.json`. Until then the app shares a `vindje://` link, which chat apps don't make tappable, plus the name and PIN.

### Builds

`frontend/eas.json` has the settings for EAS Build. `npx eas-cli build --profile preview` makes a version for test users, `--profile production` one for the stores.

### The website

The old web app still runs at https://stkickstarter.expo.app, against the same database. It stays online until the app works. Its source is in commit [`a6458e0`](https://github.com/1051158/STKickstarter/tree/a6458e0/frontend). It can't connect to a Vindje with new firmware.

### Database changes

The hosted Supabase project is `stkickstarter`. New migrations are applied to the hosted database automatically when a PR that changes `supabase/migrations/` merges to `main` (the `Supabase migrations` workflow, which also runs the database tests on every PR that touches `supabase/`). Wait for that run to finish before you make a build with code that needs the new migrations. The workflow uses the `SUPABASE_ACCESS_TOKEN` repository secret.

If the workflow fails, or to apply migrations by hand, run from the repo root:

```sh
supabase db push --remote=mgennpgusxvqywzublhc
```

The CLI needs an access token from https://supabase.com/dashboard/account/tokens, through `supabase login` or in `SUPABASE_ACCESS_TOKEN`. Keep the `--remote`: without it, `db push` and the other database commands act on the local stack. You can also rerun the workflow from the Actions tab (`Run workflow`).
