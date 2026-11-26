INSERT INTO Department (ID, NAME) VALUES
    ('2fd3f510-4660-4f8f-bc14-60a6fecefe01', '内科'),
    ('2fd3f510-4660-4f8f-bc14-60a6fecefe02', '外科'),
    ('2fd3f510-4660-4f8f-bc14-60a6fecefe03', '儿科');

INSERT INTO Doctor (ID, EMPLOYEENO, NAME, DEPARTMENT_ID) VALUES
    ('155fa132-e8d3-4ee3-93aa-13b69f2bff01', 'D001', '沈明', '2fd3f510-4660-4f8f-bc14-60a6fecefe01'),
    ('155fa132-e8d3-4ee3-93aa-13b69f2bff02', 'D002', '程宇', '2fd3f510-4660-4f8f-bc14-60a6fecefe02'),
    ('155fa132-e8d3-4ee3-93aa-13b69f2bff03', 'D003', '陆晴', '2fd3f510-4660-4f8f-bc14-60a6fecefe03');
