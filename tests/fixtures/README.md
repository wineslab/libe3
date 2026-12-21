# Test fixtures

Messages that another implementation wrote, so a libe3 change cannot break that peer without a test failing.

## aerial/e3_message_examples.json

NVIDIA's published example messages for every E3AP message type their agent speaks, copied unchanged from
`dapps/docs/e3_message_examples.json` in [NVIDIA/aerial-sample-apps](https://github.com/NVIDIA/aerial-sample-apps)
at commit `aed8e9978b3cf376f3026883a8d4a1a9e4bb08c7` (dapps v1.2.1). It is Apache-2.0, as is libe3, and keeps
its own copyright notice in the `_copyright` key. `tests/test_interop_aerial.cpp` decodes every example.

To move to a newer Aerial, replace the file with the one from the new commit, update the commit above and in
`docs/interop.md`, and let the test say what changed.
