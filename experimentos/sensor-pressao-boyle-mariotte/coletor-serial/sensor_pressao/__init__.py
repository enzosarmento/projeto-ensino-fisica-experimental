"""
Pacote de monitoramento e aquisição de dados do Medidor de Pressão.
"""

from sensor_pressao.config import Config
from sensor_pressao.models import LeituraPressao
from sensor_pressao.serial_client import SerialReader
from sensor_pressao.csv_logger import CSVLogger
from sensor_pressao.dashboard import DashboardPressao
from sensor_pressao.app import executar_aplicacao

__version__ = "1.0.0"
__all__ = [
    "Config",
    "LeituraPressao",
    "SerialReader",
    "CSVLogger",
    "DashboardPressao",
    "executar_aplicacao",
]
