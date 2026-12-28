# SPDX-License-Identifier: GPL-3.0-or-later
"""Repeats received wM-Bus telegrams over the air (SX1262 only)."""

import re

import esphome.codegen as cg
from esphome.components import wmbus_radio
import esphome.config_validation as cv
from esphome.const import CONF_ID

DEPENDENCIES = ["wmbus_radio"]

CONF_WMBUS_RADIO_ID = "wmbus_radio_id"
CONF_METERS = "meters"
CONF_TRANSMIT_MODE = "transmit_mode"
CONF_TRANSMIT_POWER = "transmit_power"
CONF_DELAY_MIN = "delay_min"
CONF_DELAY_MAX = "delay_max"
CONF_MIN_INTERVAL = "min_interval"
CONF_REPEAT_UNMARKED = "repeat_unmarked"

ns = cg.esphome_ns.namespace("wmbus_repeater")
WMBusRepeater = ns.class_("WMBusRepeater", cg.Component)
TransmitMode = ns.enum("TransmitMode")
MODES = {
    "same": TransmitMode.TRANSMIT_SAME,
    "t1": TransmitMode.TRANSMIT_T1,
    "c1": TransmitMode.TRANSMIT_C1,
}


def meter_id(value):
    # An unquoted 01234567 would be read as an octal number by YAML.
    if not isinstance(value, str) or not re.fullmatch(r"[0-9A-Fa-f]{8}", value):
        raise cv.Invalid('Write the meter ID in quotes with all 8 characters, e.g. "01234567"')
    return value.upper()


def meters(value):
    if isinstance(value, str) and value.lower() == "all":
        return "all"
    return cv.ensure_list(meter_id)(value)


def _check_delay(config):
    if config[CONF_DELAY_MAX] < config[CONF_DELAY_MIN]:
        raise cv.Invalid("delay_max must not be shorter than delay_min")
    if config[CONF_REPEAT_UNMARKED] and config[CONF_METERS] == "all":
        raise cv.Invalid("repeat_unmarked needs a list of meter IDs, not all")
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(WMBusRepeater),
            cv.GenerateID(CONF_WMBUS_RADIO_ID): cv.use_id(wmbus_radio.RadioComponent),
            cv.Optional(CONF_METERS, default=[]): meters,
            cv.Optional(CONF_TRANSMIT_MODE, default="same"): cv.enum(MODES, lower=True),
            cv.Optional(CONF_TRANSMIT_POWER, default=12): cv.int_range(min=-9, max=14),
            cv.Optional(CONF_DELAY_MIN, default="5s"): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_DELAY_MAX, default="25s"): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_MIN_INTERVAL, default="60s"): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_REPEAT_UNMARKED, default=False): cv.boolean,
        }
    ).extend(cv.COMPONENT_SCHEMA),
    _check_delay,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_radio(await cg.get_variable(config[CONF_WMBUS_RADIO_ID])))
    if config[CONF_METERS] == "all":
        cg.add(var.set_all_meters(True))
    else:
        for meter in config[CONF_METERS]:
            cg.add(var.add_meter(int(meter, 16)))
    cg.add(var.set_mode(config[CONF_TRANSMIT_MODE]))
    cg.add(var.set_power(config[CONF_TRANSMIT_POWER]))
    cg.add(var.set_delay(config[CONF_DELAY_MIN], config[CONF_DELAY_MAX]))
    cg.add(var.set_min_interval(config[CONF_MIN_INTERVAL]))
    cg.add(var.set_repeat_unmarked(config[CONF_REPEAT_UNMARKED]))
