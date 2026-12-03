import time


def scale(inputs, params, context):
    time.sleep(context.get("delay", 0))
    if context.get("fail"):
        raise ValueError("deliberate test error")
    return inputs["number"] * params["factor"]

