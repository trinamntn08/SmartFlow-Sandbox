import time


def short(inputs, params, context):
    return params["value"] + 1


def paced(inputs, params, context):
    time.sleep(0.10)
    return short(inputs, params, context)


def echo_image(inputs, params, context):
    return context["image"]
