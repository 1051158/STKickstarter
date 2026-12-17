# STKickstarter

## Assets

Design files live in [`assets/`](assets/):

- [`assets/figma/`](assets/figma/) has Figma files and exported images.
- [`assets/3d/`](assets/3d/) has 3D models. The pendant case is in [`assets/3d/enclosure/`](assets/3d/enclosure/), with STL files to print.

We work on the designs together in the [Figma file](https://www.figma.com/design/ZTAxM9YLRO8PUJfTeC3x9O/SH-KickStarter?node-id=0-1). See [`assets/README.md`](assets/README.md) before you add files.

## Hardware

- [`hardware/carrier-pcb/`](hardware/carrier-pcb/) has the KiCad project and production files of the carrier board. Read its README before you order.
- [`docs/drawings/pdf/`](docs/drawings/pdf/) has the dimensioned drawings of the case, the board document and the A3 wiring poster (in Dutch). `docs/drawings/build.sh` rebuilds them.

[`CHANGELOG.md`](CHANGELOG.md) lists what changed.

## App

The web app lives in [`frontend/`](frontend/). It's an Expo (React Native) app that we only ship for the web. The backend is [Supabase](https://supabase.com), with the database schema in [`supabase/migrations/`](supabase/migrations/).

You need Docker and [Supabase CLI](https://supabase.com/docs/guides/local-development/cli/getting-started) 3 or later for the local backend. Older versions fail on `[local_smtp]` in `supabase/config.toml`. From the repo root:

```sh
supabase start
```

This runs the backend on port 55321, so it doesn't clash with other local Supabase projects. Copy `frontend/.env.example` to `frontend/.env.local` and fill in the publishable key that `supabase status` prints. Then start the app:

```sh
cd frontend
npm install
npm run web
```

This opens http://localhost:8082. Saving a file updates the page without a full reload.

### Live version

The test version runs at https://stkickstarter.expo.app on EAS Hosting, against the hosted Supabase project `stkickstarter`. To publish a new version, run `npm run deploy` in `frontend/` (you need to be logged in with `npx eas-cli login`). New migrations are applied to the hosted database automatically when a PR that changes `supabase/migrations/` merges to `main` (the `Supabase migrations` workflow, which also runs the database tests on every PR that touches `supabase/`). Wait for that run to finish before deploying code that needs the new migrations. The workflow uses the `SUPABASE_ACCESS_TOKEN` repository secret.

If the workflow fails, or to apply migrations by hand, run from the repo root:

```sh
supabase db push --remote=mgennpgusxvqywzublhc
```

The CLI needs an access token from https://supabase.com/dashboard/account/tokens, through `supabase login` or in `SUPABASE_ACCESS_TOKEN`. Keep the `--remote`: without it, `db push` and the other database commands act on the local stack. You can also rerun the workflow from the Actions tab (`Run workflow`).
