# recipes

Every change this project makes to [ChronicleTwo](https://github.com/TheMoonPeople/ChronicleTwo)'s files. The build applies them
to its own copy of the pinned commit (`upstream.pin`); the original checkout is never touched.

A recipe is a small diff for one file (`NNNN-<path>.recipe`; `K...` for the Kazarov engine's files). ChronicleTwo's lines that
it removes or moves appear only as hashes, so a recipe carries the lines this project adds or changes, and the file is checked
before and after. Most add only a few lines, calls into `src/`. They are applied in name order.

`moonfactory/*.settle` say how a build with the MoonFactory mod loader settles the places both change.
