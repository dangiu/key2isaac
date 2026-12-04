# Code signing with SignPath Foundation

Releases are signed through [SignPath Foundation](https://signpath.org), which signs open-source
projects for free. The release job in `.github/workflows/build.yml` sends `key2isaac.exe` and
`xinput1_4.dll` to SignPath as one signing request, waits for it to be approved, and builds the
release zip from the signed files. Until SignPath is set up, releases are built unsigned.

## Before applying

The Foundation's [conditions](https://signpath.org/terms) that need something from us:

- **Already released.** The project must already be released in the form that will be signed:
  publish one unsigned release of the zip first.
- **Code signing policy.** The project's home page needs a "Code signing policy" section with the
  SignPath attribution, the team roles and a privacy statement: the README has it. Every release's
  notes link to it.
- **MFA** on GitHub and on SignPath, for everyone on the team.
- **Built in CI from this repository.** Every job before the signing request runs on
  GitHub-hosted runners, and only files built from this repository are signed.
- **Metadata.** Every signed file has product name `key2isaac` and the same product version, and
  the artifact configuration enforces both (`artifact-configuration.xml`).
- **Manual approval** of every signing request.

Then apply at <https://signpath.org/apply>.

## Once accepted

In SignPath:

1. Link the predefined trusted build system **GitHub.com** to the key2isaac project.
2. Set the project's artifact configuration to the contents of `artifact-configuration.xml`.
3. Create an API token for a user that can submit signing requests to the signing policy.

In the GitHub repository (Settings → Secrets and variables → Actions):

| Kind | Name | Value |
|---|---|---|
| Secret | `SIGNPATH_API_TOKEN` | the API token |
| Variable | `SIGNPATH_ORGANIZATION_ID` | the SignPath organization ID |
| Variable | `SIGNPATH_PROJECT_SLUG` | the project's slug |
| Variable | `SIGNPATH_SIGNING_POLICY_SLUG` | the signing policy's slug |

Setting `SIGNPATH_ORGANIZATION_ID` turns signing on.

## Releasing

1. Set the version in `common/version.h` and give it a section in `CHANGELOG.md`.
2. Push a tag `v<version>` (on `master`).
3. The release job checks the tag, the version and the changelog, then submits the signing
   request. Approve it in SignPath within an hour (the job waits that long; after that, re-run
   the job).
4. The job checks both signatures and creates a draft release with the signed zip. Review it and
   publish it on GitHub.

If SignPath rejects the request over the product version, look at how it reads the version: the
files carry `0.2.0` as text and `0.2.0.0` as numbers (`KEY2ISAAC_VERSION` and
`KEY2ISAAC_VERSION_NUM` in `common/version.h`). Pass the form it expects in the workflow's
`version` parameter.
