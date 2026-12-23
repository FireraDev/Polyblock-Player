# Release preparation

These steps do not submit a request or grant trust to this preview.

1. Verify distribution rights for all components and document contributor permissions. Review bundled assets and third-party notices. Keep private data, credentials, development builds and unrelated projects out of the repository.
2. Require MFA on the source host and signing service. Publish the names or team links for maintainers, reviewers and signing approvers. Review external changes before merging. Protect release tags and workflow files.
3. Document the release and privacy policy on the project website. Publish an unsigned build only after approval. Gather real usage or reputation evidence for the [Foundation application](https://signpath.org/apply). Read the current [terms](https://signpath.org/terms).
4. If accepted, configure trusted CI origin verification for the Player repository and restrict artifact names, product and version. Use manual approval for every release. Add the required Foundation attribution and links on the repository and download page once applicable.
5. Sign the project-owned app host, managed DLL and native DLL. Package the approved signed payload without rebuilding it. Configure the Inno uninstaller signing step and sign the final installer. Do not sign upstream DLLs with the project certificate. Verify signatures and test install, launch, upgrade and uninstall on a clean protected Windows machine.
6. Publish only verified release files. Never give a pull request access to signing credentials.

The current workflow builds unsigned files and runs tests. Signing integration depends on provider approval and is intentionally absent.
