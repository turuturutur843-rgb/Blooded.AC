# AI Instructions

## Release titles and release notes

Every published release must have a clear, reasonable title and a complete list of everything changed since the previous release.

### Release title
- Use a concise, descriptive title that reflects the main purpose or most important changes in the release.
- Include the release version in the title.
- Do not use vague titles such as "Update", "New Release", or only the version number.
- Keep the wording professional and understandable to users.

Recommended format:

`Blooded.AC vX.Y.Z — <short description of the main changes>`

### Complete change list
- Include every change shipped in the release. Do not list only the headline feature or a hand-picked selection.
- Review all commits and merged pull requests included since the previous release/tag before writing the notes.
- Cover new features, menu changes, mod and gameplay changes, fixes, improvements, removals, compatibility changes, server/launcher changes, and other user-visible or operational changes whenever they are part of that release.
- Group related changes under clear headings when that makes the list easier to read.
- Describe each change clearly enough that users understand what was added, changed, fixed, or removed.
- Do not claim that a change is included unless it is actually present in the release.
- Do not omit small fixes just because they are less important than the headline feature.
- Mention known issues or important upgrade/compatibility notes when applicable.

Before publishing, verify that the release title is descriptive and that the notes account for every change between the previous release and the new release. Never publish a release with an empty, generic, or incomplete change list.
