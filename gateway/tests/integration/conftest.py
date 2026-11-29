import os

import pytest


def pytest_collection_modifyitems(config, items):
    if os.environ.get("RUN_INTEGRATION") == "1":
        return
    skip = pytest.mark.skip(reason="set RUN_INTEGRATION=1 (needs the Docker stack)")
    for item in items:
        if "integration" in item.keywords:
            item.add_marker(skip)


@pytest.fixture
def sim_nodes_factory():
    from .stack import sim_nodes

    started = []

    def factory(**kwargs):
        sim = sim_nodes.SimNodes(host="localhost", port=1885, **kwargs)
        sim.start()
        started.append(sim)
        return sim

    yield factory
    for sim in started:
        sim.stop()
