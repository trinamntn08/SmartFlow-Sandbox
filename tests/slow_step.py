import time

from smartflow import Progress


def scale(inputs, params, context):
    yield inputs["number"]
    yield Progress(0.5)
    time.sleep(context.get("delay", 0))
    if context.get("fail"):
        raise ValueError("deliberate test error")
    return inputs["number"] * params["factor"]

