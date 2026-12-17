"""Seeed reTerminal Sticky Music Assistant controller."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

DEPENDENCIES = ["esp32", "wifi", "i2c", "display", "http_request"]
AUTO_LOAD = ["json", "web_server_base", "unicode"]
MULTI_CONF = False

ns = cg.esphome_ns.namespace("sticky_music")
StickyMusic = ns.class_("StickyMusic", cg.Component)
CONFIG_SCHEMA = cv.Schema({cv.GenerateID(): cv.declare_id(StickyMusic)}).extend(
    cv.COMPONENT_SCHEMA
)


async def to_code(config):
    controller = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(controller, config)
