FROM ubuntu:16.04

ENV DEBIAN_FRONTEND=noninteractive \
    NB_USER=jovyan \
    NB_UID=1000 \
    HOME=/home/jovyan \
    CONDA_DIR=/opt/conda \
    PARAVIEW_DIR=/opt/paraview-5.12

# 1. 创建 BinderHub 必需的 jovyan 用户
RUN useradd -m -s /bin/bash -N -u $NB_UID $NB_USER

# 2. 安装系统原生 GCC/GFortran 5.4.0 及编译工具
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates \
    wget \
    file \
    apt-utils \
    build-essential \
    gfortran \
    g++ \
    gcc \
    vim \
    cmake \
    libgl1-mesa-glx \
    libglib2.0-0 \
    libsm6 \
    libxext6 \
    libxrender1 \
    libfontconfig1 \
    && rm -rf /var/lib/apt/lists/*

# 3. 源码编译安装精确的 MPICH 3.0.4（原生使用系统默认的 gfortran 5.4.0）
RUN cd /tmp \
    && wget -q https://www.mpich.org/static/downloads/3.0.4/mpich-3.0.4.tar.gz \
    && tar -xzf mpich-3.0.4.tar.gz \
    && cd mpich-3.0.4 \
    && ./configure --prefix=/usr/local --enable-shared \
    && make -j$(nproc) \
    && make install \
    && ldconfig \
    && rm -rf /tmp/mpich-3.0.4*

RUN cd /tmp \
    && wget -q "https://www.paraview.org/paraview-downloads/download.php?submit=Download&version=v5.12&type=binary&os=Linux&downloadFile=ParaView-5.12.1-osmesa-MPI-Linux-Python3.10-x86_64.tar.gz" -O paraview.tar.gz \
    && mkdir -p ${PARAVIEW_DIR} \
    && tar -xzf paraview.tar.gz -C ${PARAVIEW_DIR} --strip-components=1 \
    && rm -f /tmp/paraview.tar.gz    

# 4. 安装独立的 Miniconda（Python 3.9）专门运行 JupyterHub 和 JupyterLab
RUN wget -q https://repo.anaconda.com/miniconda/Miniconda3-py39_4.9.2-Linux-x86_64.sh -O /tmp/miniconda.sh \
    && bash /tmp/miniconda.sh -b -p ${CONDA_DIR} \
    && rm -f /tmp/miniconda.sh \
    && ${CONDA_DIR}/bin/pip install --no-cache-dir notebook jupyterlab jupyterhub jupyter-server-proxy trame trame-vtk trame-vuetify ipywidgets \
    && chown -R ${NB_USER}:users ${CONDA_DIR}

ENV PATH=${CONDA_DIR}/bin:${PARAVIEW_DIR}/bin:/usr/local/bin:$PATH
#ENV PYTHONPATH=${PARAVIEW_DIR}/lib/python3.10/site-packages
ENV LD_LIBRARY_PATH=${PARAVIEW_DIR}/lib:/usr/local/lib:$LD_LIBRARY_PATH
ENV SHELL=/bin/bash

# 5. 拷贝仓库文件并切换至普通用户运行
COPY . ${HOME}
RUN chown -R ${NB_USER}:users ${HOME}
RUN SITE_PKGS=$(${CONDA_DIR}/bin/python -c "import site; print(site.getsitepackages()[0])") \
    && echo "${PARAVIEW_DIR}/lib/python3.10/site-packages" > "${SITE_PKGS}/paraview.pth"

RUN mkdir -p /home/jovyan/shared && chown -R ${NB_USER}:users /home/jovyan/shared

USER ${NB_USER}
WORKDIR ${HOME}

CMD ["jupyter", "notebook", "--ip=0.0.0.0"]
